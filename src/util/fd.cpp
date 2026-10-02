#include "util/fd.h"

#if defined(ROUTELAB_LINUX)
#include <unistd.h>
#endif

namespace routelab {

UniqueFd::UniqueFd(UniqueFd&& other) noexcept {
  fd_ = other.fd_;
  other.fd_ = -1;
}

UniqueFd& UniqueFd::operator=(UniqueFd&& other) noexcept {
  if (this == &other) return *this;
  reset();
  fd_ = other.fd_;
  other.fd_ = -1;
  return *this;
}

UniqueFd::~UniqueFd() { reset(); }

int UniqueFd::release() {
  int out = fd_;
  fd_ = -1;
  return out;
}

void UniqueFd::reset(int fd) {
  if (fd_ == fd) return;
  if (fd_ >= 0) {
#if defined(ROUTELAB_LINUX)
    ::close(fd_);
#endif
  }
  fd_ = fd;
}

}  // namespace routelab
