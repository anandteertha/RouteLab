#pragma once

#include <cstdint>
#include <string>

namespace routelab {

struct FlowKey {
  uint32_t src_ip = 0;
  uint32_t dst_ip = 0;
  uint16_t src_port = 0;
  uint16_t dst_port = 0;
  uint8_t proto = 0;

  bool operator==(const FlowKey& o) const;
};

struct FlowKeyHash {
  size_t operator()(const FlowKey& k) const noexcept;
};

std::string IpToString(uint32_t be_ip);
bool ParseIp4(const std::string& s, uint32_t* out_be);

struct Cidr {
  uint32_t net_be = 0;
  uint32_t mask_be = 0;
  int prefix = 0;

  bool Match(uint32_t be_ip) const;
};

bool ParseCidr(const std::string& s, Cidr* out);

}  // namespace routelab
