#pragma once

#include <cstdint>

namespace routelab {

struct UdpHdr {
  uint16_t src_port;
  uint16_t dst_port;
  uint16_t len;
  uint16_t checksum;
};

}  // namespace routelab
