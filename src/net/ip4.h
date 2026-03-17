#pragma once

#include <cstdint>

namespace routelab {

// Minimal IPv4 header view (no options).
struct Ip4Hdr {
  uint8_t ver_ihl;
  uint8_t tos;
  uint16_t total_len;
  uint16_t id;
  uint16_t frag_off;
  uint8_t ttl;
  uint8_t proto;
  uint16_t checksum;
  uint32_t src;
  uint32_t dst;
};

inline uint8_t ip4_version(const Ip4Hdr& h) { return (h.ver_ihl >> 4) & 0xF; }
inline uint8_t ip4_ihl(const Ip4Hdr& h) { return (h.ver_ihl & 0x0F) * 4; }

}  // namespace routelab
