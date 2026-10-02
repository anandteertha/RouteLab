#pragma once

#include <cstdint>
#include <string>

namespace routelab {

/** Five-tuple key using in_addr byte representation and network-order ports. */
struct FlowKey {
  uint32_t src_ip = 0; ///< Source IPv4 bytes as stored by inet_pton.
  uint32_t dst_ip = 0; ///< Destination IPv4 bytes as stored by inet_pton.
  uint16_t src_port = 0; ///< Network-order source port, zero for other protocols.
  uint16_t dst_port = 0; ///< Network-order destination port, zero for other protocols.
  uint8_t proto = 0; ///< IPv4 protocol field.

  /** Compare every tuple component for flow accounting. */
  bool operator==(const FlowKey& o) const;
};

/** Hash a complete five-tuple for sharded and unordered maps. */
struct FlowKeyHash {
  /** Produce a size_t hash; equality is resolved by FlowKey. */
  size_t operator()(const FlowKey& k) const noexcept;
};

/** Convert in_addr byte representation into dotted decimal text. */
std::string IpToString(uint32_t be_ip);
/** Parse dotted IPv4 into in_addr byte representation; false on invalid syntax. */
bool ParseIp4(const std::string& s, uint32_t* out_be);

/** Canonical IPv4 network and mask for policy lookup. */
struct Cidr {
  uint32_t net_be = 0; ///< Network bytes in in_addr representation.
  uint32_t mask_be = 0; ///< Mask bytes in in_addr representation.
  int prefix = 0; ///< Number of fixed high-order bits, 0..32.

  /** Test whether an address lies inside this prefix. */
  bool Match(uint32_t be_ip) const;
};

/** Parse CIDR, rejecting malformed or noncanonical network addresses. */
bool ParseCidr(const std::string& s, Cidr* out);

}  // namespace routelab
