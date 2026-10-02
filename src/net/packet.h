#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace routelab {

/** Move-owned complete TUN datagram and processing metadata. */
struct Packet {
  std::vector<uint8_t> bytes; ///< Full IPv4 datagram; owned by one stage at a time.
  int in_if = -1; ///< Config::tuns index of TUN read.
  int out_if = -1; ///< Config::tuns index selected for egress.
  int64_t ingress_ns = 0; ///< Monotonic nanoseconds immediately after TUN read.

  /** Empty packet for reader to fill. */
  Packet() = default;
  /** Take ownership of an existing datagram buffer. */
  explicit Packet(std::vector<uint8_t>&& b) : bytes(std::move(b)) {}
};

}  // namespace routelab
