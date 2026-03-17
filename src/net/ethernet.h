#pragma once

#include <cstdint>

namespace routelab {

struct EthHdr {
  uint8_t dst[6];
  uint8_t src[6];
  uint16_t ethertype;
};

}  // namespace routelab
