#include "net/tun.h"

#include "util/log.h"

#if defined(ROUTELAB_LINUX)
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <cstdlib>
#endif

namespace routelab {

bool TunDevice::Open(const std::string& name, int mtu) {
#if !defined(ROUTELAB_LINUX)
  (void)name;
  (void)mtu;
  Log::Error("event=tun_open_failed msg=\"not supported on this platform\"");
  return false;
#else
  mtu_ = (mtu > 0) ? mtu : 1500;
  int fd = ::open("/dev/net/tun", O_RDWR | O_NONBLOCK);
  if (fd < 0) {
    Log::Error("event=tun_open_failed err=\"%s\"", std::strerror(errno));
    return false;
  }

  ifreq ifr;
  std::memset(&ifr, 0, sizeof(ifr));
  ifr.ifr_flags = IFF_TUN | IFF_NO_PI;
  std::snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", name.c_str());
  if (::ioctl(fd, TUNSETIFF, &ifr) < 0) {
    Log::Error("event=tun_setiff_failed name=\"%s\" err=\"%s\"", name.c_str(), std::strerror(errno));
    ::close(fd);
    return false;
  }

  fd_.reset(fd);
  name_ = ifr.ifr_name;
  Log::Info("event=tun_opened name=\"%s\" mtu=%d", name_.c_str(), mtu_);
  return true;
#endif
}

bool TunDevice::SetAddr(const std::string& cidr) {
#if !defined(ROUTELAB_LINUX)
  (void)cidr;
  return false;
#else
  if (cidr.empty()) return true;
  // Best-effort helper; this keeps C++ code simpler and relies on common iproute2.
  // In production we'd use netlink.
  std::string cmd = "ip link set dev " + name_ + " mtu " + std::to_string(mtu_) + " && "
                    "ip addr add " + cidr + " dev " + name_ + " && "
                    "ip link set dev " + name_ + " up";
  int rc = std::system(cmd.c_str());
  if (rc != 0) {
    Log::Warn("event=tun_setaddr_failed name=\"%s\" rc=%d", name_.c_str(), rc);
    return false;
  }
  return true;
#endif
}

int TunDevice::Read(uint8_t* buf, size_t len) {
#if !defined(ROUTELAB_LINUX)
  (void)buf;
  (void)len;
  return -1;
#else
  int rc = static_cast<int>(::read(fd_.get(), buf, len));
  if (rc < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
  return rc;
#endif
}

int TunDevice::Write(const uint8_t* buf, size_t len) {
#if !defined(ROUTELAB_LINUX)
  (void)buf;
  (void)len;
  return -1;
#else
  int rc = static_cast<int>(::write(fd_.get(), buf, len));
  if (rc < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
  return rc;
#endif
}

}  // namespace routelab
