#include "pipeline/pipeline.h"

#include "cli/control_server.h"
#include "net/checksum.h"
#include "net/ip4.h"
#include "net/udp.h"
#include "util/log.h"
#include "util/time.h"

#if defined(ROUTELAB_LINUX)
#include <poll.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>

namespace routelab {

FlowTable::FlowTable() : shards_(64) {}

void FlowTable::Record(const FlowKey& k, uint64_t bytes, int64_t now_ns) {
  const size_t idx = FlowKeyHash{}(k) % shards_.size();
  auto& sh = shards_[idx];
  std::lock_guard<std::mutex> lk(sh.mu);
  auto& st = sh.m[k];
  st.packets++;
  st.bytes += bytes;
  st.last_seen_ns = now_ns;
}

std::vector<std::pair<FlowKey, FlowStats>> FlowTable::TopNByBytes(size_t n) const {
  std::vector<std::pair<FlowKey, FlowStats>> all;
  for (const auto& sh : shards_) {
    std::lock_guard<std::mutex> lk(sh.mu);
    for (const auto& kv : sh.m) all.push_back(kv);
  }
  std::sort(all.begin(), all.end(),
            [](const auto& a, const auto& b) { return a.second.bytes > b.second.bytes; });
  if (all.size() > n) all.resize(n);
  return all;
}

static bool ParseIpv4Flow(const Packet& p, FlowKey* out_key, uint32_t* out_dst_be) {
  if (p.bytes.size() < sizeof(Ip4Hdr)) return false;
  const auto* ip = reinterpret_cast<const Ip4Hdr*>(p.bytes.data());
  if (ip4_version(*ip) != 4) return false;
  const uint8_t ihl = ip4_ihl(*ip);
  if (ihl < sizeof(Ip4Hdr) || p.bytes.size() < ihl) return false;

  FlowKey k;
  k.src_ip = ip->src;
  k.dst_ip = ip->dst;
  k.proto = ip->proto;

  // For UDP/TCP parse ports; otherwise keep 0.
  const uint8_t* l4 = p.bytes.data() + ihl;
  const size_t l4_len = p.bytes.size() - ihl;
  if (k.proto == 17 /*UDP*/ && l4_len >= sizeof(UdpHdr)) {
    const auto* u = reinterpret_cast<const UdpHdr*>(l4);
    k.src_port = u->src_port;
    k.dst_port = u->dst_port;
  } else if (k.proto == 6 /*TCP*/ && l4_len >= 4) {
    // first 4 bytes: src/dst ports
    std::memcpy(&k.src_port, l4, 2);
    std::memcpy(&k.dst_port, l4 + 2, 2);
  }

  *out_key = k;
  *out_dst_be = k.dst_ip;
  return true;
}

static void ApplyDstRewrite(Packet& p, uint32_t new_dst_be) {
  if (p.bytes.size() < sizeof(Ip4Hdr)) return;
  auto* ip = reinterpret_cast<Ip4Hdr*>(p.bytes.data());
  if (ip4_version(*ip) != 4) return;
  const uint8_t ihl = ip4_ihl(*ip);
  if (ihl < sizeof(Ip4Hdr) || p.bytes.size() < ihl) return;

  ip->dst = new_dst_be;
  ip->checksum = 0;
  ip->checksum = IpChecksum(reinterpret_cast<const uint8_t*>(ip), ihl);
}

bool Pipeline::Start(const Config& cfg, std::atomic<bool>& stop_flag) {
  cfg_ = cfg;
  stop_ = &stop_flag;

  if (!policy_.Load(cfg_)) return false;

  // Recreate bounded queues with configured capacity (cheap: just assign new instances).
  q_rx_parse_ = BoundedQueue<Packet>(static_cast<size_t>(cfg_.queue_capacity));
  q_parse_policy_ = BoundedQueue<Parsed>(static_cast<size_t>(cfg_.queue_capacity));
  q_policy_tx_ = BoundedQueue<Decided>(static_cast<size_t>(cfg_.queue_capacity));

  // Open TUNs.
  tuns_.clear();
  tuns_.resize(cfg_.tuns.size());
  for (size_t i = 0; i < cfg_.tuns.size(); i++) {
    const auto& tc = cfg_.tuns[i];
    if (!tuns_[i].Open(tc.name, tc.mtu)) return false;
    if (!tc.addr.empty()) tuns_[i].SetAddr(tc.addr);
  }

  control_ = std::make_unique<ControlServer>(cfg_.control_socket_path, cfg_, policy_, tel_, flows_, *stop_);
  control_->Start();

  const int rxN = std::max(1, cfg_.rx_threads);
  const int pN = std::max(1, cfg_.parse_threads);
  const int polN = std::max(1, cfg_.policy_threads);
  const int txN = std::max(1, cfg_.tx_threads);

  rx_threads_.reserve(rxN);
  for (int i = 0; i < rxN; i++) rx_threads_.emplace_back([this] { RxLoop(); });
  parse_threads_.reserve(pN);
  for (int i = 0; i < pN; i++) parse_threads_.emplace_back([this] { ParseLoop(); });
  policy_threads_.reserve(polN);
  for (int i = 0; i < polN; i++) policy_threads_.emplace_back([this] { PolicyLoop(); });
  tx_threads_.reserve(txN);
  for (int i = 0; i < txN; i++) tx_threads_.emplace_back([this] { TxLoop(); });

  Log::Info("event=pipeline_started rx=%d parse=%d policy=%d tx=%d cap=%d",
            rxN, pN, polN, txN, cfg_.queue_capacity);
  return true;
}

void Pipeline::Join() {
  for (auto& t : rx_threads_) t.join();
  q_rx_parse_.Close();
  for (auto& t : parse_threads_) t.join();
  q_parse_policy_.Close();
  for (auto& t : policy_threads_) t.join();
  q_policy_tx_.Close();
  for (auto& t : tx_threads_) t.join();
  if (control_) control_->Stop();

  Log::Info("event=pipeline_summary rx_packets=%llu tx_packets=%llu drops_parse=%llu drops_filter=%llu drops_no_route=%llu",
            static_cast<unsigned long long>(tel_.rx_packets.load()),
            static_cast<unsigned long long>(tel_.tx_packets.load()),
            static_cast<unsigned long long>(tel_.drop_parse_error.load()),
            static_cast<unsigned long long>(tel_.drop_filter.load()),
            static_cast<unsigned long long>(tel_.drop_no_route.load()));
}

void Pipeline::RxLoop() {
#if !defined(ROUTELAB_LINUX)
  while (!stop_->load(std::memory_order_relaxed)) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  return;
#else
  // All RX threads poll all interfaces (simple; acceptable baseline). They compete on reads.
  std::vector<pollfd> fds;
  fds.resize(tuns_.size());
  for (size_t i = 0; i < tuns_.size(); i++) {
    fds[i].fd = tuns_[i].fd();
    fds[i].events = POLLIN;
    fds[i].revents = 0;
  }

  std::vector<uint8_t> buf(65536);
  while (!stop_->load(std::memory_order_relaxed)) {
    int rc = ::poll(fds.data(), static_cast<nfds_t>(fds.size()), 50);
    if (rc <= 0) continue;
    for (size_t i = 0; i < fds.size(); i++) {
      if (!(fds[i].revents & POLLIN)) continue;
      int n = tuns_[i].Read(buf.data(), buf.size());
      if (n <= 0) continue;
      tel_.rx_packets.fetch_add(1, std::memory_order_relaxed);
      tel_.rx_bytes.fetch_add(static_cast<uint64_t>(n), std::memory_order_relaxed);
      Packet p;
      p.in_if = static_cast<int>(i);
      p.bytes.assign(buf.begin(), buf.begin() + n);
      q_rx_parse_.Push(std::move(p));  // backpressure here
    }
  }
#endif
}

void Pipeline::ParseLoop() {
  while (!stop_->load(std::memory_order_relaxed)) {
    auto opt = q_rx_parse_.Pop();
    if (!opt) break;
    auto t0 = UnixNanosNow();
    Parsed out;
    out.pkt = std::move(*opt);
    out.t0_ns = t0;
    out.ok = ParseIpv4Flow(out.pkt, &out.key, &out.dst_be);
    auto t1 = UnixNanosNow();
    tel_.h_parse_ns.Record(static_cast<uint64_t>(t1 - t0));
    q_parse_policy_.Push(std::move(out));
  }
}

void Pipeline::PolicyLoop() {
  while (!stop_->load(std::memory_order_relaxed)) {
    auto opt = q_parse_policy_.Pop();
    if (!opt) break;
    auto t0 = UnixNanosNow();
    Parsed in = std::move(*opt);
    Decided out;
    out.pkt = std::move(in.pkt);
    out.t0_ns = in.t0_ns;

    if (!in.ok) {
      out.drop = true;
      out.reason = DropReason::parse_error;
      tel_.drop_parse_error.fetch_add(1, std::memory_order_relaxed);
      q_policy_tx_.Push(std::move(out));
      continue;
    }

    flows_.Record(in.key, out.pkt.bytes.size(), t0);

    auto pr = policy_.Evaluate(in.dst_be);
    if (pr.drop) {
      out.drop = true;
      out.reason = pr.reason;
      if (pr.reason == DropReason::filter_drop) tel_.drop_filter.fetch_add(1, std::memory_order_relaxed);
      if (pr.reason == DropReason::no_route) tel_.drop_no_route.fetch_add(1, std::memory_order_relaxed);
      q_policy_tx_.Push(std::move(out));
      continue;
    }

    if (pr.rewrite_dst) ApplyDstRewrite(out.pkt, pr.new_dst_be);
    out.pkt.out_if = pr.out_if;

    auto t1 = UnixNanosNow();
    tel_.h_policy_ns.Record(static_cast<uint64_t>(t1 - t0));
    q_policy_tx_.Push(std::move(out));
  }
}

void Pipeline::TxLoop() {
  while (!stop_->load(std::memory_order_relaxed)) {
    auto opt = q_policy_tx_.Pop();
    if (!opt) break;
    auto t0 = UnixNanosNow();
    Decided d = std::move(*opt);
    if (d.drop) {
      // drops already accounted in policy; parse drops accounted too.
      continue;
    }
    int out = d.pkt.out_if;
    if (out < 0 || static_cast<size_t>(out) >= tuns_.size()) {
      tel_.drop_tx_error.fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    int n = tuns_[out].Write(d.pkt.bytes.data(), d.pkt.bytes.size());
    if (n > 0) {
      tel_.tx_packets.fetch_add(1, std::memory_order_relaxed);
      tel_.tx_bytes.fetch_add(static_cast<uint64_t>(n), std::memory_order_relaxed);
      auto t1 = UnixNanosNow();
      tel_.h_tx_ns.Record(static_cast<uint64_t>(t1 - t0));
      tel_.h_e2e_ns.Record(static_cast<uint64_t>(t1 - d.t0_ns));
    } else if (n < 0) {
      tel_.drop_tx_error.fetch_add(1, std::memory_order_relaxed);
    }
  }
}

}  // namespace routelab

