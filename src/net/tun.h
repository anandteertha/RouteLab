#pragma once

#include "util/fd.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace routelab {

/** Move-only owner of one namespace-associated nonblocking TUN descriptor. */
class TunDevice {
 public:
  TunDevice() = default;
  TunDevice(const TunDevice&) = delete;
  TunDevice& operator=(const TunDevice&) = delete;
  /** Transfer descriptor and configuration without reopening a device. */
  TunDevice(TunDevice&&) noexcept = default;
  /** Replace owned descriptor, closing the prior descriptor first. */
  TunDevice& operator=(TunDevice&&) noexcept = default;

  /** Enter an existing namespace, open an exclusive TUN, and restore namespace. */
  bool Open(const std::string& name, int mtu, const std::string& netns = {});
  /** Configure MTU/address/up with checked ip argv calls; false on any failure. */
  bool SetAddr(const std::string& cidr);

  /** Borrow the open descriptor; -1 before successful Open. */
  int fd() const { return fd_.get(); }
  /** Interface name given to TUNSETIFF. */
  const std::string& name() const { return name_; }
  /** Configured maximum IP datagram size in bytes. */
  int mtu() const { return mtu_; }

  /** Read one datagram; returns bytes, or -1 with errno on failure. */
  int Read(uint8_t* buf, size_t len);
  /** Write one datagram; caller must handle EAGAIN and short writes. */
  int Write(const uint8_t* buf, size_t len);

 private:
  UniqueFd fd_; ///< Sole owner; closing destroys nonpersistent TUN.
  std::string name_; ///< Validated short interface name.
  std::string netns_; ///< Existing netns name for checked setup commands.
  int mtu_ = 1500; ///< Egress IP datagram limit in bytes.
};

}  // namespace routelab
