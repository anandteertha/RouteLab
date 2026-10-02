#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace routelab {
/** IPv4 parse outcome; options and fragments are deliberately unsupported. */
enum class Ip4Status {
  ok, ///< Complete datagram in the supported unfragmented subset.
  short_packet, ///< Fewer than the minimum 20 header bytes.
  version, ///< Not IPv4.
  ihl, ///< Header length below five words.
  options, ///< Header longer than five words; options unsupported.
  length, ///< Total length conflicts with header or TUN read size.
  checksum, ///< IPv4 header one's-complement checksum invalid.
  fragment, ///< Reserved/MF/offset bits require unsupported fragmentation handling.
  address ///< Source or destination outside supported unicast address classes.
};
/** Validated fields. Addresses use the same in_addr byte representation as inet_pton. */
struct Ip4View {
  uint32_t src_be = 0; ///< Source address in in_addr byte representation.
  uint32_t dst_be = 0; ///< Destination address in in_addr byte representation.
  uint16_t total_length = 0; ///< Complete IPv4 datagram bytes.
  uint16_t frag = 0; ///< Fragment flags and offset from wire header.
  uint8_t ttl = 0; ///< Remaining hop budget before forwarding.
  uint8_t protocol = 0; ///< Encapsulated protocol number.
};
/** Parse one complete TUN IPv4 datagram; trailing bytes are rejected. */
Ip4Status ParseIp4Packet(const uint8_t* data, size_t len, Ip4View& out);
/** Decrement a validated packet's TTL and recompute its wire checksum. Requires TTL > 1. */
void DecrementTtl(std::vector<uint8_t>& packet);
/** RFC 1812 suppression for ICMP errors, given a validated original datagram. */
bool MaySendIcmpError(const uint8_t* packet, const Ip4View& view);
/** Make an ICMP error with original header and eight payload bytes, or empty on suppression. */
std::vector<uint8_t> MakeIcmpError(const uint8_t* packet, const Ip4View& view,
                                   uint32_t source_be, uint8_t type, uint8_t code,
                                   uint16_t next_hop_mtu = 0);
}  // namespace routelab
