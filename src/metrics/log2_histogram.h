#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace routelab {

/** Approximate nanosecond histogram with power-of-two buckets.
 * Percentile outputs are lower bucket bounds, not exact percentile values.
 */
class Log2Histogram {
 public:
  /** Initialize 64 power-of-two buckets without further resizing. */
  Log2Histogram();

  /** Record a nonnegative nanosecond duration under a mutex. */
  void Record(uint64_t value);
  /** Return lower bucket bound containing nearest-rank 50th percentile. */
  uint64_t P50() const;
  /** Return lower bucket bound containing nearest-rank 95th percentile. */
  uint64_t P95() const;
  /** Return lower bucket bound containing nearest-rank 99th percentile. */
  uint64_t P99() const;
  /** Number of observations recorded, including zeros. */
  uint64_t Count() const;

  /** Single line of count and lower-bound percentile values, in nanoseconds. */
  std::string Summary() const;

 private:
  /** Find lower bucket bound at a percentage in [0,100]. */
  uint64_t Percentile(double p) const;
  /** Map a duration to its base-two bucket index. */
  static size_t BucketFor(uint64_t v);
  /** Return inclusive low boundary for an index. */
  static uint64_t BucketLow(size_t b);

  mutable std::mutex mu_; ///< Protects buckets and total count.
  std::vector<uint64_t> buckets_; ///< Fixed counts by powers of two.
  uint64_t count_ = 0; ///< Total number of recorded durations.
};

}  // namespace routelab
