#include "net/ip4.h"
#include "net/checksum.h"
#include <algorithm>
#include <cstring>

namespace routelab {
namespace {
/** Read exactly two network-order bytes after caller bounds validation. */
uint16_t U16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
/** Store a host-order 16-bit value as two network-order bytes. */
void Put16(uint8_t* p, uint16_t v) { p[0] = static_cast<uint8_t>(v >> 8); p[1] = static_cast<uint8_t>(v); }
/** Reject source/destination classes unsupported for unicast forwarding. */
bool BadAddress(const uint8_t* p) {
  return p[0] == 0 || p[0] == 127 || p[0] >= 224 ||
         (p[0] == 255 && p[1] == 255 && p[2] == 255 && p[3] == 255);
}
}  // namespace

Ip4Status ParseIp4Packet(const uint8_t* p, size_t n, Ip4View& out) {
  if (n < 20) return Ip4Status::short_packet;
  if ((p[0] >> 4) != 4) return Ip4Status::version;
  if ((p[0] & 15) < 5) return Ip4Status::ihl;
  if ((p[0] & 15) != 5) return Ip4Status::options;
  const uint16_t total = U16(p + 2);
  if (total < 20 || total != n) return Ip4Status::length;
  if (IpChecksum(p, 20) != 0) return Ip4Status::checksum;
  const uint16_t frag = U16(p + 6);
  if (frag & 0x8000) return Ip4Status::fragment;
  if (frag & 0x3fff) return Ip4Status::fragment;
  if (BadAddress(p + 12) || BadAddress(p + 16)) return Ip4Status::address;
  std::memcpy(&out.src_be, p + 12, 4);
  std::memcpy(&out.dst_be, p + 16, 4);
  out.total_length = total;
  out.frag = frag;
  out.ttl = p[8];
  out.protocol = p[9];
  return Ip4Status::ok;
}

void DecrementTtl(std::vector<uint8_t>& p) {
  --p[8];
  p[10] = p[11] = 0;
  Put16(p.data() + 10, IpChecksum(p.data(), 20));
}

bool MaySendIcmpError(const uint8_t* p, const Ip4View& v) {
  if (v.ttl == 0 || (v.protocol == 1 && v.total_length >= 21 &&
      (p[20] == 3 || p[20] == 4 || p[20] == 5 || p[20] == 11 || p[20] == 12))) return false;
  return true;
}

std::vector<uint8_t> MakeIcmpError(const uint8_t* p, const Ip4View& v,
                                   uint32_t src, uint8_t type, uint8_t code, uint16_t mtu) {
  if (!MaySendIcmpError(p, v)) return {};
  const size_t quote = std::min<size_t>(v.total_length, 28);
  std::vector<uint8_t> out(20 + 8 + quote, 0);
  out[0] = 0x45;
  Put16(out.data() + 2, static_cast<uint16_t>(out.size()));
  out[8] = 64;
  out[9] = 1;
  std::memcpy(out.data() + 12, &src, 4);
  std::memcpy(out.data() + 16, &v.src_be, 4);
  out[20] = type;
  out[21] = code;
  if (type == 3 && code == 4) Put16(out.data() + 26, mtu);
  std::memcpy(out.data() + 28, p, quote);
  Put16(out.data() + 22, IpChecksum(out.data() + 20, out.size() - 20));
  Put16(out.data() + 10, IpChecksum(out.data(), 20));
  return out;
}
}  // namespace routelab
