#include "net/flow.h"

#include <arpa/inet.h>

#include <cstring>
#include <sstream>

namespace routelab {

bool FlowKey::operator==(const FlowKey& o) const {
  return src_ip == o.src_ip && dst_ip == o.dst_ip && src_port == o.src_port && dst_port == o.dst_port &&
         proto == o.proto;
}

size_t FlowKeyHash::operator()(const FlowKey& k) const noexcept {
  // simple mix
  uint64_t x = static_cast<uint64_t>(k.src_ip) ^ (static_cast<uint64_t>(k.dst_ip) << 1);
  x ^= static_cast<uint64_t>(k.src_port) << 32;
  x ^= static_cast<uint64_t>(k.dst_port) << 48;
  x ^= static_cast<uint64_t>(k.proto) << 24;
  x ^= (x >> 33);
  x *= 0xff51afd7ed558ccdULL;
  x ^= (x >> 33);
  return static_cast<size_t>(x);
}

std::string IpToString(uint32_t be_ip) {
  char buf[INET_ADDRSTRLEN] = {};
  in_addr a;
  a.s_addr = be_ip;
  if (!inet_ntop(AF_INET, &a, buf, sizeof(buf))) return {};
  return std::string(buf);
}

bool ParseIp4(const std::string& s, uint32_t* out_be) {
  in_addr a;
  if (inet_pton(AF_INET, s.c_str(), &a) != 1) return false;
  *out_be = a.s_addr;
  return true;
}

bool Cidr::Match(uint32_t be_ip) const { return (be_ip & mask_be) == (net_be & mask_be); }

bool ParseCidr(const std::string& s, Cidr* out) {
  auto slash = s.find('/');
  std::string ip = (slash == std::string::npos) ? s : s.substr(0, slash);
  int prefix = 32;
  if (slash != std::string::npos) {
    const auto part = s.substr(slash + 1);
    if (part.empty() || part.size() > 2) return false;
    prefix = 0;
    for (char c : part) {
      if (c < '0' || c > '9') return false;
      prefix = prefix * 10 + c - '0';
    }
    if (prefix > 32) return false;
  }
  uint32_t be_ip = 0;
  if (!ParseIp4(ip, &be_ip)) return false;

  uint32_t mask_h = (prefix == 0) ? 0 : (0xFFFFFFFFu << (32 - prefix));
  uint32_t mask_be = htonl(mask_h);

  if ((be_ip & mask_be) != be_ip) return false;
  out->net_be = be_ip;
  out->mask_be = mask_be;
  out->prefix = prefix;
  return true;
}

}  // namespace routelab
