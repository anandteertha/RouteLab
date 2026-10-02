#pragma once

namespace routelab {

/** RAII owner of one Linux file descriptor; movable but not copyable. */
class UniqueFd {
 public:
  /** Create an empty owner. */
  UniqueFd() = default;
  /** Adopt an already open descriptor. */
  explicit UniqueFd(int fd) : fd_(fd) {}
  UniqueFd(const UniqueFd&) = delete;
  UniqueFd& operator=(const UniqueFd&) = delete;
  /** Steal descriptor, leaving source empty. */
  UniqueFd(UniqueFd&& other) noexcept;
  /** Close current descriptor then steal source descriptor. */
  UniqueFd& operator=(UniqueFd&& other) noexcept;
  /** Close the owned descriptor if present. */
  ~UniqueFd();

  /** Borrow descriptor without transfer; -1 if empty. */
  int get() const { return fd_; }
  /** Transfer descriptor to caller without closing it. */
  int release();
  /** Close previous descriptor and adopt replacement, or become empty. */
  void reset(int fd = -1);
  /** True exactly when a descriptor is owned. */
  explicit operator bool() const { return fd_ >= 0; }

 private:
  int fd_ = -1; ///< Sole owned descriptor or -1.
};

}  // namespace routelab
