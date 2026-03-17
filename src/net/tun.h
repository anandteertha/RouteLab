#pragma once

#include "util/fd.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace routelab {

class TunDevice {
 public:
  TunDevice() = default;
  TunDevice(const TunDevice&) = delete;
  TunDevice& operator=(const TunDevice&) = delete;

  bool Open(const std::string& name, int mtu);
  bool SetAddr(const std::string& cidr);  // best-effort helper (uses `ip`)

  int fd() const { return fd_.get(); }
  const std::string& name() const { return name_; }
  int mtu() const { return mtu_; }

  // Returns bytes read/written; -1 on error.
  int Read(uint8_t* buf, size_t len);
  int Write(const uint8_t* buf, size_t len);

 private:
  UniqueFd fd_;
  std::string name_;
  int mtu_ = 1500;
};

}  // namespace routelab
