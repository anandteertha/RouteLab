#pragma once

#include <cstdint>
#include <vector>

namespace routelab {

struct Packet {
  std::vector<uint8_t> bytes;
  int in_if = -1;   // index into Config::tuns
  int out_if = -1;  // chosen output interface

  Packet() = default;
  explicit Packet(std::vector<uint8_t>&& b) : bytes(std::move(b)) {}
};

}  // namespace routelab
