/** Focused deterministic tests for wire format, policy, config, and queue semantics. */
#include "config/config.h"
#include "net/checksum.h"
#include "net/flow.h"
#include "net/ip4.h"
#include "pipeline/bounded_queue.h"
#include "policy/policy.h"
#include "util/json_min.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace routelab;
namespace {
std::vector<uint8_t> Datagram() {
  std::vector<uint8_t> p(28, 0);
  p[0] = 0x45; p[2] = 0; p[3] = 28; p[8] = 64; p[9] = 17;
  p[12] = 10; p[13] = 1; p[14] = 0; p[15] = 2;
  p[16] = 10; p[17] = 2; p[18] = 0; p[19] = 2;
  const auto sum = IpChecksum(p.data(), 20);
  p[10] = static_cast<uint8_t>(sum >> 8); p[11] = static_cast<uint8_t>(sum);
  return p;
}
void PacketTests() {
  auto p = Datagram();
  Ip4View v;
  assert(ParseIp4Packet(p.data(), p.size(), v) == Ip4Status::ok);
  assert(IpChecksum(p.data(), 20) == 0);
  assert(ParseIp4Packet(p.data(), 19, v) == Ip4Status::short_packet);
  p.push_back(0);
  assert(ParseIp4Packet(p.data(), p.size(), v) == Ip4Status::length);
  p.pop_back(); p[0] = 0x46;
  assert(ParseIp4Packet(p.data(), p.size(), v) == Ip4Status::options);
  p[0] = 0x45; p[6] = 0x20;
  assert(ParseIp4Packet(p.data(), p.size(), v) == Ip4Status::checksum);
  p = Datagram(); p[8] = 2;
  DecrementTtl(p);
  assert(p[8] == 1 && IpChecksum(p.data(), 20) == 0);
  p = Datagram();
  uint32_t src;
  assert(ParseIp4("10.1.0.1", &src));
  auto reply = MakeIcmpError(p.data(), v, src, 11, 0);
  assert(reply.size() == 56 && reply[20] == 11);
  assert(IpChecksum(reply.data(), 20) == 0);
  assert(IpChecksum(reply.data() + 20, reply.size() - 20) == 0);
  auto mtu_reply = MakeIcmpError(p.data(), v, src, 3, 4, 1200);
  assert(mtu_reply[20] == 3 && mtu_reply[21] == 4 && mtu_reply[26] == 4 && mtu_reply[27] == 176);
  p = Datagram(); p[6] = 0x20; p[10] = p[11] = 0;
  auto fragment_sum = IpChecksum(p.data(), 20);
  p[10] = static_cast<uint8_t>(fragment_sum >> 8); p[11] = static_cast<uint8_t>(fragment_sum);
  assert(ParseIp4Packet(p.data(), p.size(), v) == Ip4Status::fragment);
  std::mt19937 generator(12345);
  for (int i = 0; i < 10000; ++i) {
    const size_t n = generator() % 80;
    std::vector<uint8_t> input(n);
    for (auto& byte : input) byte = static_cast<uint8_t>(generator());
    (void)ParseIp4Packet(input.data(), input.size(), v);
  }
  p = Datagram();
  p[9] = 1; p[20] = 3; v.protocol = 1;
  assert(!MaySendIcmpError(p.data(), v));
}
void RouteTests() {
  Cidr cidr;
  assert(ParseCidr("0.0.0.0/0", &cidr));
  assert(!ParseCidr("10.1.1.1/24", &cidr));
  assert(!ParseCidr("1.2.3.4/999", &cidr));
  assert(!ParseCidr("1.2.3.4/abc", &cidr));
  Config cfg;
  cfg.tuns = {{"a", "", "", "", 1500}, {"b", "", "", "", 1500}};
  cfg.routes = {{"0.0.0.0/0", "a", ""}, {"10.2.0.0/16", "b", ""}, {"10.2.0.2/32", "a", ""}};
  Policy policy;
  assert(policy.Load(cfg));
  uint32_t dst;
  assert(ParseIp4("10.2.0.2", &dst) && policy.Evaluate(dst).out_if == 0);
  assert(ParseIp4("10.2.1.2", &dst) && policy.Evaluate(dst).out_if == 1);
  assert(ParseIp4("8.8.8.8", &dst) && policy.Evaluate(dst).out_if == 0);
  cfg.routes.push_back(cfg.routes.back());
  assert(!policy.Load(cfg));
  cfg.routes.clear();
  cfg.filters = {{"8.8.8.8/32", true}};
  assert(policy.Load(cfg));
  assert(policy.Evaluate(dst).reason == DropReason::filter_drop);
  assert(ParseIp4("1.1.1.1", &dst) && policy.Evaluate(dst).reason == DropReason::no_route);
}
void QueueTests() {
  bool threw = false;
  try { BoundedQueue<int> invalid(0, BoundedQueue<int>::Policy::wait); }
  catch (const std::invalid_argument&) { threw = true; }
  assert(threw);
  BoundedQueue<int> drop(1, BoundedQueue<int>::Policy::drop_new);
  assert(drop.Push(1) && !drop.Push(2));
  assert(drop.HighWater() == 1 && *drop.Pop() == 1);
  assert(drop.Close() == 0 && !drop.Pop());
  BoundedQueue<int> wait(1, BoundedQueue<int>::Policy::wait);
  assert(wait.Push(1));
  bool rejected = false;
  std::thread producer([&] { rejected = !wait.Push(2); });
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  assert(wait.Close() == 1);
  producer.join();
  assert(rejected);
}
void ConfigTests() {
  const char* path = "/tmp/routelab-unit-config.json";
  { std::ofstream file(path); file << R"({"tuns":[{"name":"a"}],"queue_capacity":0})"; }
  Config cfg;
  assert(!cfg.Load(path));
  { std::ofstream file(path); file << R"({"tuns":[{"name":"a"}],"queue_capacity":8})"; }
  Config good;
  assert(good.Load(path));
  { std::ofstream file(path); file << R"({"tuns":[{"name":"a","mtu":2147483648}]})"; }
  assert(!cfg.Load(path));
  { std::ofstream file(path); file << R"({"tuns":[{"name":"a","addr":17}]})"; }
  assert(!cfg.Load(path));
  { std::ofstream file(path); file << R"({"tuns":[{"name":"a"}],"queue_capcity":8})"; }
  assert(!cfg.Load(path));
  assert(!ParseJson(R"({"x":1,"x":2})"));
  assert(!ParseJson(R"({"x":01})"));
  assert(!ParseJson(std::string(65, '[') + "0" + std::string(65, ']')));
  std::remove(path);
}
}  // namespace
int main() { PacketTests(); RouteTests(); QueueTests(); ConfigTests(); }
