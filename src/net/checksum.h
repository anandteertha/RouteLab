#pragma once

#include <cstddef>
#include <cstdint>

namespace routelab {

/** Compute one's-complement checksum over network-order bytes, including odd tail. */
uint16_t IpChecksum(const uint8_t* data, size_t len);

}  // namespace routelab
