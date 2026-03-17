#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace routelab {

// A tiny histogram suitable for latency (nanoseconds).
// Buckets are log2-based (powers of two), which is good enough for p50/p95/p99 telemetry.
class HdrHistogram {
 public:
  HdrHistogram();

  void Record(uint64_t value);
  uint64_t P50() const;
  uint64_t P95() const;
  uint64_t P99() const;
  uint64_t Count() const;

  // Returns a single-line summary: count=... p50=... p95=... p99=...
  std::string Summary() const;

 private:
  uint64_t Percentile(double p) const;
  static size_t BucketFor(uint64_t v);
  static uint64_t BucketLow(size_t b);

  mutable std::mutex mu_;
  std::vector<uint64_t> buckets_;
  uint64_t count_ = 0;
};

}  // namespace routelab
