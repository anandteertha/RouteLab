#include "metrics/log2_histogram.h"

#include <cmath>
#include <sstream>

namespace routelab {
namespace {
/** One bucket per power of two, covering all uint64_t durations. */
constexpr size_t kBuckets = 64;
}

Log2Histogram::Log2Histogram() : buckets_(kBuckets, 0) {}

size_t Log2Histogram::BucketFor(uint64_t v) {
  if (v == 0) return 0;
  // floor(log2(v))
  size_t b = 0;
  while (v >>= 1) b++;
  if (b >= kBuckets) b = kBuckets - 1;
  return b;
}

uint64_t Log2Histogram::BucketLow(size_t b) { return (b == 0) ? 0ULL : (1ULL << b); }

void Log2Histogram::Record(uint64_t value) {
  const auto b = BucketFor(value);
  std::lock_guard<std::mutex> lk(mu_);
  buckets_[b]++;
  count_++;
}

uint64_t Log2Histogram::Count() const {
  std::lock_guard<std::mutex> lk(mu_);
  return count_;
}

uint64_t Log2Histogram::Percentile(double p) const {
  std::lock_guard<std::mutex> lk(mu_);
  if (count_ == 0) return 0;
  const uint64_t want = static_cast<uint64_t>(std::ceil((p / 100.0) * count_));
  uint64_t run = 0;
  for (size_t b = 0; b < buckets_.size(); b++) {
    run += buckets_[b];
    if (run >= want) return BucketLow(b);
  }
  return BucketLow(buckets_.size() - 1);
}

uint64_t Log2Histogram::P50() const { return Percentile(50.0); }
uint64_t Log2Histogram::P95() const { return Percentile(95.0); }
uint64_t Log2Histogram::P99() const { return Percentile(99.0); }

std::string Log2Histogram::Summary() const {
  std::ostringstream ss;
  ss << "count=" << Count() << " p50=" << P50() << " p95=" << P95() << " p99=" << P99();
  return ss.str();
}

}  // namespace routelab
