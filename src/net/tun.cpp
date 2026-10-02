#include "net/tun.h"
#include "util/log.h"

#if defined(ROUTELAB_LINUX)
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <exception>
#include <vector>

namespace routelab {
namespace {
#if defined(ROUTELAB_LINUX)
/** Restrict names used in namespace paths and interface setup argv. */
bool SafeName(const std::string& s) {
  if (s.empty() || s.size() >= IFNAMSIZ) return false;
  for (char c : s) if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
                       !(c >= '0' && c <= '9') && c != '_' && c != '-') return false;
  return true;
}

/** Execute iproute2 with fixed argv boundaries before worker threads exist. */
bool RunIp(const std::vector<std::string>& args) {
  std::vector<char*> argv{const_cast<char*>("ip")};
  for (const auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
  argv.push_back(nullptr);
  const pid_t pid = ::fork();
  if (pid == 0) { ::execvp("ip", argv.data()); _exit(127); }
  if (pid < 0) return false;
  int status = 0;
  while (::waitpid(pid, &status, 0) < 0) if (errno != EINTR) return false;
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif
}  // namespace

bool TunDevice::Open(const std::string& name, int mtu, const std::string& netns) {
#if !defined(ROUTELAB_LINUX)
  (void)name; (void)mtu; (void)netns;
  return false;
#else
  if (!SafeName(name) || (!netns.empty() && !SafeName(netns)) || mtu < 68 || mtu > 65535) return false;
  UniqueFd original;
  UniqueFd target;
  if (!netns.empty()) {
    original.reset(::open("/proc/self/ns/net", O_RDONLY | O_CLOEXEC));
    target.reset(::open(("/var/run/netns/" + netns).c_str(), O_RDONLY | O_CLOEXEC));
    if (!original || !target || ::setns(target.get(), CLONE_NEWNET) != 0) return false;
  }
  UniqueFd tun(::open("/dev/net/tun", O_RDWR | O_NONBLOCK | O_CLOEXEC));
  bool ok = false;
  if (tun) {
    ifreq ifr{};
    ifr.ifr_flags = static_cast<short>(IFF_TUN | IFF_NO_PI | IFF_TUN_EXCL);
    std::memcpy(ifr.ifr_name, name.c_str(), name.size());
    ok = ::ioctl(tun.get(), TUNSETIFF, &ifr) == 0;
  }
  const int saved_errno = errno;
  if (original && ::setns(original.get(), CLONE_NEWNET) != 0) {
    Log::Error("event=netns_restore_failed err=\"%s\"", std::strerror(errno));
    std::terminate();
  }
  if (!ok) {
    Log::Error("event=tun_open_failed name=\"%s\" err=\"%s\"", name.c_str(), std::strerror(saved_errno));
    return false;
  }
  fd_ = std::move(tun);
  name_ = name;
  netns_ = netns;
  mtu_ = mtu;
  return true;
#endif
}

bool TunDevice::SetAddr(const std::string& cidr) {
#if !defined(ROUTELAB_LINUX)
  (void)cidr;
  return false;
#else
  std::vector<std::string> base;
  if (!netns_.empty()) base = {"-n", netns_};
  auto mtu_args = base;
  mtu_args.insert(mtu_args.end(), {"link", "set", "dev", name_, "mtu", std::to_string(mtu_)});
  if (!RunIp(mtu_args)) return false;
  if (!cidr.empty()) {
    auto addr_args = base;
    addr_args.insert(addr_args.end(), {"addr", "add", cidr, "dev", name_});
    if (!RunIp(addr_args)) return false;
  }
  auto up_args = base;
  up_args.insert(up_args.end(), {"link", "set", "dev", name_, "up"});
  return RunIp(up_args);
#endif
}

int TunDevice::Read(uint8_t* buf, size_t len) {
#if defined(ROUTELAB_LINUX)
  return static_cast<int>(::read(fd_.get(), buf, len));
#else
  (void)buf; (void)len; return -1;
#endif
}

int TunDevice::Write(const uint8_t* buf, size_t len) {
#if defined(ROUTELAB_LINUX)
  return static_cast<int>(::write(fd_.get(), buf, len));
#else
  (void)buf; (void)len; return -1;
#endif
}
}  // namespace routelab
