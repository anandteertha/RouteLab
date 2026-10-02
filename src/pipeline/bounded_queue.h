#pragma once
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>
#include <queue>
#include <stdexcept>
#include <utility>

namespace routelab {
/** Packet-count-bounded FIFO. Close discards queued entries and wakes all waiters. */
template <class T> class BoundedQueue {
 public:
  /** Full-queue behavior; wait is interruptible through Close. */
  enum class Policy {
    drop_new, ///< Reject an arriving value immediately at capacity.
    wait ///< Block producer until capacity or Close.
  };
  /** Set positive packet capacity before threading; throws invalid_argument for zero. */
  explicit BoundedQueue(size_t capacity, Policy policy) : capacity_(capacity), policy_(policy) {
    if (capacity == 0) throw std::invalid_argument("queue capacity must be positive");
  }
  BoundedQueue(const BoundedQueue&) = delete;
  BoundedQueue& operator=(const BoundedQueue&) = delete;
  /** Return false when full under drop_new or after close. */
  bool Push(T&& value) {
    std::unique_lock lock(mu_);
    if (policy_ == Policy::wait) full_.wait(lock, [&] { return closed_ || q_.size() < capacity_; });
    if (closed_ || q_.size() >= capacity_) return false;
    q_.push(std::move(value));
    if (q_.size() > high_water_) high_water_ = q_.size();
    empty_.notify_one();
    return true;
  }
  /** Return no value after close, even if packets were queued. */
  std::optional<T> Pop() {
    std::unique_lock lock(mu_);
    empty_.wait(lock, [&] { return closed_ || !q_.empty(); });
    if (closed_) return std::nullopt;
    T value = std::move(q_.front());
    q_.pop();
    full_.notify_one();
    return value;
  }
  /** Discard queued values; returns their count. Idempotent. */
  size_t Close() {
    std::lock_guard lock(mu_);
    closed_ = true;
    const size_t discarded = q_.size();
    while (!q_.empty()) q_.pop();
    full_.notify_all();
    empty_.notify_all();
    return discarded;
  }
  /** Current queued value count; protected snapshot. */
  size_t Size() const { std::lock_guard lock(mu_); return q_.size(); }
  /** Maximum value count observed before or after Close. */
  size_t HighWater() const { std::lock_guard lock(mu_); return high_water_; }
 private:
  const size_t capacity_; ///< Immutable maximum number of queued values.
  const Policy policy_; ///< Immutable behavior at capacity.
  mutable std::mutex mu_; ///< Protects all mutable queue state.
  std::condition_variable full_; ///< Wakes wait-policy producers after pop/close.
  std::condition_variable empty_; ///< Wakes consumer after push/close.
  std::queue<T> q_; ///< FIFO of move-owned values.
  size_t high_water_ = 0; ///< Largest q_ size observed under mutex.
  bool closed_ = false; ///< Terminal state; no subsequent push/pop succeeds.
};
}  // namespace routelab
