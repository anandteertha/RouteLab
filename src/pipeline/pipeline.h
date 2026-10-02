#pragma once
#include "config/config.h"
#include "metrics/log2_histogram.h"
#include "net/flow.h"
#include "net/packet.h"
#include "net/tun.h"
#include "pipeline/bounded_queue.h"
#include "policy/policy.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace routelab {
/** Per-flow counts; last_seen_ns uses steady_clock and is process-local. */
struct FlowStats {
  uint64_t packets = 0; ///< Number of accepted packets seen for this five-tuple.
  uint64_t bytes = 0; ///< IPv4 datagram bytes, including IP headers.
  int64_t last_seen_ns = 0; ///< Process-local monotonic timestamp of latest packet.
};
/** Sharded flow accounting shared by worker and control thread. */
class FlowTable {
 public:
  /** Allocate fixed shards before packet processing begins. */
  FlowTable();
  /** Count a validated datagram; safe concurrently with control queries. */
  void Record(const FlowKey& key, uint64_t bytes, int64_t now_ns);
  /** Snapshot and sort flows by bytes; ties have no promised order. */
  std::vector<std::pair<FlowKey, FlowStats>> TopNByBytes(size_t n) const;
  /** Count packets whose new five-tuple could not be stored at shard capacity. */
  uint64_t Overflow() const { return overflow_.load(); }
 private:
  /** Lock and rows that move together for one hash partition. */
  struct Shard {
    mutable std::mutex mu; ///< Protects rows for both update and snapshot.
    std::unordered_map<FlowKey, FlowStats, FlowKeyHash> rows; ///< Flow counts in this partition.
  };
  std::vector<Shard> shards_; ///< Fixed 64-partition table; never resized.
  std::atomic<uint64_t> overflow_{0}; ///< New-flow records omitted at capacity.
};
/** Atomic counters and approximate base-two nanosecond histograms. */
struct Telemetry {
  std::atomic<uint64_t> rx_packets{0}; ///< Datagrams read from TUN.
  std::atomic<uint64_t> rx_bytes{0}; ///< Bytes read from TUN.
  std::atomic<uint64_t> tx_packets{0}; ///< Original datagrams fully written to egress.
  std::atomic<uint64_t> tx_bytes{0}; ///< Original datagram bytes fully written.
  std::atomic<uint64_t> drop_parse_error{0}; ///< All IPv4 parser rejections.
  std::atomic<uint64_t> drop_options{0}; ///< Unsupported IP options; subset of parse errors.
  std::atomic<uint64_t> drop_fragment{0}; ///< Unsupported fragments; subset of parse errors.
  std::atomic<uint64_t> drop_filter{0}; ///< Matching destination filter discards.
  std::atomic<uint64_t> drop_no_route{0}; ///< Destinations without a policy route.
  std::atomic<uint64_t> drop_ttl{0}; ///< TTL zero or one before forwarding.
  std::atomic<uint64_t> drop_mtu{0}; ///< Datagram exceeds selected egress MTU.
  std::atomic<uint64_t> drop_queue{0}; ///< Rejected queue pushes before shutdown.
  std::atomic<uint64_t> drop_shutdown{0}; ///< Queued datagrams discarded on close.
  std::atomic<uint64_t> drop_tx_error{0}; ///< Selected egress could not accept full write.
  std::atomic<uint64_t> read_error{0}; ///< Nontransient TUN read/poll failures.
  std::atomic<uint64_t> write_error{0}; ///< Full-write failures including timeouts.
  std::atomic<uint64_t> icmp_generated{0}; ///< Complete ICMP error writes.
  std::atomic<uint64_t> icmp_suppressed{0}; ///< Errors not sent due to rule, rate or path.
  Log2Histogram h_queue_ns; ///< Post-read to worker-pop residence, nanoseconds.
  Log2Histogram h_processing_ns; ///< Post-read to complete egress write, nanoseconds.
  std::atomic<uint64_t> queue_current{0}; ///< Last sampled number of queued packets.
  std::atomic<uint64_t> queue_high_water{0}; ///< Maximum observed queue occupancy.
};
class ControlServer; ///< Defined separately to keep the pipeline interface small.
/** Owns TUNs, the packet queue, threads and control socket. */
class Pipeline {
 public:
  /** Construct an inert pipeline; Start performs resource acquisition. */
  Pipeline();
  /** Request stop and join if startup reached the threaded phase. */
  ~Pipeline();
  Pipeline(const Pipeline&) = delete;
  Pipeline& operator=(const Pipeline&) = delete;
  /** Open/configure TUNs and launch threads; false leaves owned resources reclaimable. */
  bool Start(const Config& config, std::atomic<bool>& stop);
  /** Wait for stop, discard queue, wake and join threads; call once after Start. */
  void Join();
 private:
  /** Read one namespace-associated TUN until stop. */
  void RxLoop(size_t index);
  /** Serially validate, decide and transmit queued datagrams. */
  void WorkerLoop();
  /** Retry nonblocking writes within bounded polls; require complete datagram. */
  bool WritePacket(int index, const std::vector<uint8_t>& bytes);
  /** Generate a rate-limited ICMP error through a policy return route. */
  void SendError(const Packet& original, uint8_t type, uint8_t code, uint16_t mtu = 0);
  Config config_; ///< Immutable after Start; also retained for control views.
  std::atomic<bool>* stop_ = nullptr; ///< Borrowed application stop flag; outlives threads.
  Policy policy_; ///< Immutable compiled routes and filters after Start.
  std::vector<TunDevice> tuns_; ///< Owns one namespace-associated descriptor per endpoint.
  std::unique_ptr<BoundedQueue<Packet>> queue_; ///< Owns the single packet-count FIFO.
  std::vector<std::thread> readers_; ///< One poll/read loop per TUN.
  std::thread worker_; ///< Sole policy and forwarding worker.
  Telemetry telemetry_; ///< Shared thread-safe counters and histograms.
  FlowTable flows_; ///< Sharded validated-flow counts.
  std::unique_ptr<ControlServer> control_; ///< Owns listening UNIX socket and thread.
  bool joined_ = true; ///< True when no pipeline threads require joining.
  int64_t icmp_window_ns_ = 0; ///< Worker-only start of current one-second rate window.
  unsigned icmp_window_count_ = 0; ///< Worker-only ICMP attempts in that window.
};
}  // namespace routelab
