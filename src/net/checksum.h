#pragma once

#include <cstddef>
#include <cstdint>

namespace routelab {

uint16_t IpChecksum(const uint8_t* data, size_t len);

}  // namespace routelab
