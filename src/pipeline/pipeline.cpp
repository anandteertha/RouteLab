#include "pipeline/pipeline.h"
#include "cli/control_server.h"
#include "net/ip4.h"
#include "util/log.h"
#include "util/time.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>
#if defined(ROUTELAB_LINUX)
#include <poll.h>
#endif

namespace routelab {
Pipeline::Pipeline() = default;
FlowTable::FlowTable() : shards_(64) {}
void FlowTable::Record(const FlowKey& key, uint64_t bytes, int64_t now_ns) {
  auto& shard = shards_[FlowKeyHash{}(key) % shards_.size()];
  std::lock_guard lock(shard.mu);
  if (!shard.rows.contains(key) && shard.rows.size() >= 1024) { ++overflow_; return; }
  auto& row = shard.rows[key];
  ++row.packets; row.bytes += bytes; row.last_seen_ns = now_ns;
}
std::vector<std::pair<FlowKey, FlowStats>> FlowTable::TopNByBytes(size_t n) const {
  std::vector<std::pair<FlowKey, FlowStats>> all;
  for (const auto& shard : shards_) {
    std::lock_guard lock(shard.mu);
    for (const auto& row : shard.rows) all.push_back(row);
  }
  std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second.bytes > b.second.bytes; });
  if (all.size() > n) all.resize(n);
  return all;
}

Pipeline::~Pipeline() {
  if (!joined_) { stop_->store(true); Join(); }
}

bool Pipeline::Start(const Config& config, std::atomic<bool>& stop) {
  config_ = config;
  stop_ = &stop;
  if (!policy_.Load(config_)) return false;
  queue_ = std::make_unique<BoundedQueue<Packet>>(static_cast<size_t>(config.queue_capacity),
      config.queue_policy == "wait" ? BoundedQueue<Packet>::Policy::wait : BoundedQueue<Packet>::Policy::drop_new);
  tuns_.reserve(config.tuns.size());
  for (const auto& tc : config.tuns) {
    TunDevice tun;
    if (!tun.Open(tc.name, tc.mtu, tc.netns) || !tun.SetAddr(tc.addr)) return false;
    tuns_.push_back(std::move(tun));
  }
  control_ = std::make_unique<ControlServer>(config.control_socket_path, config_, policy_, telemetry_, flows_, stop);
  if (!control_->Start()) return false;
  joined_ = false;
  try {
    worker_ = std::thread([this] { WorkerLoop(); });
    for (size_t i = 0; i < tuns_.size(); ++i) readers_.emplace_back([this, i] { RxLoop(i); });
  } catch (...) {
    stop.store(true);
    Join();
    return false;
  }
  Log::Info("event=pipeline_started tuns=%llu capacity=%d policy=%s",
            static_cast<unsigned long long>(tuns_.size()), config.queue_capacity, config.queue_policy.c_str());
  return true;
}

void Pipeline::Join() {
  if (joined_) return;
  while (!stop_->load(std::memory_order_relaxed)) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  telemetry_.drop_shutdown += queue_->Close();
  if (control_) control_->Stop();
  for (auto& reader : readers_) if (reader.joinable()) reader.join();
  if (worker_.joinable()) worker_.join();
  joined_ = true;
  Log::Info("event=pipeline_summary rx=%llu tx=%llu queue_drop=%llu shutdown_drop=%llu",
    static_cast<unsigned long long>(telemetry_.rx_packets.load()),
    static_cast<unsigned long long>(telemetry_.tx_packets.load()),
    static_cast<unsigned long long>(telemetry_.drop_queue.load()),
    static_cast<unsigned long long>(telemetry_.drop_shutdown.load()));
}

void Pipeline::RxLoop(size_t index) {
#if defined(ROUTELAB_LINUX)
  std::vector<uint8_t> buffer(65536);
  pollfd fd{tuns_[index].fd(), POLLIN, 0};
  while (!stop_->load(std::memory_order_relaxed)) {
    const int ready = ::poll(&fd, 1, 50);
    if (ready < 0) { if (errno != EINTR) ++telemetry_.read_error; continue; }
    if (!ready || !(fd.revents & POLLIN)) continue;
    const int n = tuns_[index].Read(buffer.data(), buffer.size());
    if (n < 0) { if (errno != EAGAIN && errno != EINTR) ++telemetry_.read_error; continue; }
    if (!n) continue;
    ++telemetry_.rx_packets;
    telemetry_.rx_bytes += static_cast<uint64_t>(n);
    Packet packet;
    packet.in_if = static_cast<int>(index);
    packet.ingress_ns = SteadyNanosNow();
    packet.bytes.assign(buffer.begin(), buffer.begin() + n);
    if (!queue_->Push(std::move(packet))) {
      if (stop_->load()) ++telemetry_.drop_shutdown;
      else ++telemetry_.drop_queue;
    }
    telemetry_.queue_current = queue_->Size();
    const auto high = queue_->HighWater();
    auto prior = telemetry_.queue_high_water.load();
    while (high > prior && !telemetry_.queue_high_water.compare_exchange_weak(prior, high)) {}
  }
#else
  (void)index;
#endif
}

bool Pipeline::WritePacket(int index, const std::vector<uint8_t>& bytes) {
#if defined(ROUTELAB_LINUX)
  if (index < 0 || static_cast<size_t>(index) >= tuns_.size()) return false;
  pollfd fd{tuns_[index].fd(), POLLOUT, 0};
  for (int tries = 0; tries < 10 && !stop_->load(); ++tries) {
    const int n = tuns_[index].Write(bytes.data(), bytes.size());
    if (n == static_cast<int>(bytes.size())) return true;
    if (n > 0) { ++telemetry_.write_error; return false; }
    if (n < 0 && errno != EAGAIN && errno != EINTR) { ++telemetry_.write_error; return false; }
    if (::poll(&fd, 1, 10) < 0 && errno != EINTR) { ++telemetry_.write_error; return false; }
  }
#else
  (void)index; (void)bytes;
#endif
  ++telemetry_.write_error;
  return false;
}

void Pipeline::SendError(const Packet& original, uint8_t type, uint8_t code, uint16_t mtu) {
  Ip4View view;
  if (ParseIp4Packet(original.bytes.data(), original.bytes.size(), view) != Ip4Status::ok ||
      !MaySendIcmpError(original.bytes.data(), view)) { ++telemetry_.icmp_suppressed; return; }
  const int64_t now = SteadyNanosNow();
  if (now - icmp_window_ns_ >= 1000000000LL) { icmp_window_ns_ = now; icmp_window_count_ = 0; }
  if (icmp_window_count_++ >= 10) { ++telemetry_.icmp_suppressed; return; }
  const auto addr = config_.tuns[original.in_if].router_ip;
  uint32_t src = 0;
  if (!ParseIp4(addr.substr(0, addr.find('/')), &src)) { ++telemetry_.icmp_suppressed; return; }
  const auto route = policy_.Evaluate(view.src_be);
  if (route.drop) { ++telemetry_.icmp_suppressed; return; }
  auto reply = MakeIcmpError(original.bytes.data(), view, src, type, code, mtu);
  if (!reply.empty() && WritePacket(route.out_if, reply)) ++telemetry_.icmp_generated;
  else ++telemetry_.icmp_suppressed;
}

void Pipeline::WorkerLoop() {
  while (auto value = queue_->Pop()) {
    Packet packet = std::move(*value);
    const int64_t start = SteadyNanosNow();
    telemetry_.h_queue_ns.Record(static_cast<uint64_t>(start - packet.ingress_ns));
    telemetry_.queue_current = queue_->Size();
    Ip4View view;
    const auto status = ParseIp4Packet(packet.bytes.data(), packet.bytes.size(), view);
    if (status != Ip4Status::ok) {
      ++telemetry_.drop_parse_error;
      if (status == Ip4Status::options) ++telemetry_.drop_options;
      if (status == Ip4Status::fragment) ++telemetry_.drop_fragment;
      continue;
    }
    FlowKey key{view.src_be, view.dst_be, 0, 0, view.protocol};
    if ((view.protocol == 6 || view.protocol == 17) && packet.bytes.size() >= 24) {
      std::memcpy(&key.src_port, packet.bytes.data() + 20, 2);
      std::memcpy(&key.dst_port, packet.bytes.data() + 22, 2);
    }
    flows_.Record(key, packet.bytes.size(), start);
    if (view.ttl <= 1) { ++telemetry_.drop_ttl; SendError(packet, 11, 0); continue; }
    const auto decision = policy_.Evaluate(view.dst_be);
    if (decision.drop) {
      if (decision.reason == DropReason::filter_drop) ++telemetry_.drop_filter;
      else { ++telemetry_.drop_no_route; SendError(packet, 3, 0); }
      continue;
    }
    if (packet.bytes.size() > static_cast<size_t>(tuns_[decision.out_if].mtu())) {
      ++telemetry_.drop_mtu;
      SendError(packet, 3, 4, static_cast<uint16_t>(tuns_[decision.out_if].mtu()));
      continue;
    }
    if (config_.service_delay_us) std::this_thread::sleep_for(std::chrono::microseconds(config_.service_delay_us));
    DecrementTtl(packet.bytes);
    if (WritePacket(decision.out_if, packet.bytes)) {
      ++telemetry_.tx_packets;
      telemetry_.tx_bytes += packet.bytes.size();
      telemetry_.h_processing_ns.Record(static_cast<uint64_t>(SteadyNanosNow() - packet.ingress_ns));
    } else ++telemetry_.drop_tx_error;
  }
}
}  // namespace routelab
