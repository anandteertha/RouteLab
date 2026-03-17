#pragma once

#include "config/config.h"
#include "metrics/hdr_histogram.h"
#include "net/flow.h"
#include "net/packet.h"
#include "net/tun.h"
#include "pipeline/bounded_queue.h"
#include "policy/policy.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <memory>
#include <vector>

namespace routelab {

struct FlowStats {
  uint64_t packets = 0;
  uint64_t bytes = 0;
  int64_t last_seen_ns = 0;
};

class FlowTable {
 public:
  FlowTable();
  void Record(const FlowKey& k, uint64_t bytes, int64_t now_ns);
  std::vector<std::pair<FlowKey, FlowStats>> TopNByBytes(size_t n) const;

 private:
  struct Shard {
    mutable std::mutex mu;
    std::unordered_map<FlowKey, FlowStats, FlowKeyHash> m;
  };
  std::vector<Shard> shards_;
};

struct Telemetry {
  std::atomic<uint64_t> rx_packets{0}, rx_bytes{0};
  std::atomic<uint64_t> tx_packets{0}, tx_bytes{0};
  std::atomic<uint64_t> drop_parse_error{0};
  std::atomic<uint64_t> drop_filter{0};
  std::atomic<uint64_t> drop_no_route{0};
  std::atomic<uint64_t> drop_tx_error{0};

  HdrHistogram h_parse_ns;
  HdrHistogram h_policy_ns;
  HdrHistogram h_tx_ns;
  HdrHistogram h_e2e_ns;
};

class ControlServer;

class Pipeline {
 public:
  bool Start(const Config& cfg, std::atomic<bool>& stop_flag);
  void Join();

 private:
  struct Parsed {
    Packet pkt;
    bool ok = false;
    FlowKey key;
    uint32_t dst_be = 0;
    int64_t t0_ns = 0;  // ingress timestamp
  };
  struct Decided {
    Packet pkt;
    bool drop = false;
    DropReason reason = DropReason::none;
    int64_t t0_ns = 0;
  };

  void RxLoop();
  void ParseLoop();
  void PolicyLoop();
  void TxLoop();

  std::atomic<bool>* stop_ = nullptr;
  Config cfg_;
  Policy policy_;

  std::vector<TunDevice> tuns_;

  BoundedQueue<Packet> q_rx_parse_{1024};
  BoundedQueue<Parsed> q_parse_policy_{1024};
  BoundedQueue<Decided> q_policy_tx_{1024};

  std::vector<std::thread> rx_threads_;
  std::vector<std::thread> parse_threads_;
  std::vector<std::thread> policy_threads_;
  std::vector<std::thread> tx_threads_;

  Telemetry tel_;
  FlowTable flows_;

  std::unique_ptr<ControlServer> control_;
};

}  // namespace routelab
