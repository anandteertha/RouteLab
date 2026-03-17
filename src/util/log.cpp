#include "util/log.h"
#include "util/time.h"

#include <cstdio>
#include <mutex>

namespace routelab {
namespace {
std::mutex g_mu;
}  // namespace

void Log::Init() {}

void Log::VPrint(const char* level, const char* fmt, va_list ap) {
  const auto ts = UnixNanosNow();
  std::lock_guard<std::mutex> lk(g_mu);
  std::fprintf(stderr, "ts=%lld level=%s ", static_cast<long long>(ts), level);
  std::vfprintf(stderr, fmt, ap);
  std::fprintf(stderr, "\n");
}

void Log::Info(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  VPrint("INFO", fmt, ap);
  va_end(ap);
}

void Log::Warn(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  VPrint("WARN", fmt, ap);
  va_end(ap);
}

void Log::Error(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  VPrint("ERROR", fmt, ap);
  va_end(ap);
}

}  // namespace routelab
