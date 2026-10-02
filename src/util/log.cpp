#include "util/log.h"
#include "util/time.h"

#include <cstdio>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <string_view>

namespace routelab {
namespace {
/** Serialize complete stderr records from all daemon threads. */
std::mutex g_mu;
/** Highest event severity emitted; configured once before threads launch. */
std::atomic<int> g_level{2};
}  // namespace

void Log::Init() {
  const char* value = std::getenv("ROUTELAB_LOG_LEVEL");
  if (!value) return;
  const std::string_view level(value);
  if (level == "off") g_level = -1;
  else if (level == "error") g_level = 0;
  else if (level == "warn") g_level = 1;
  else g_level = 2;
}

void Log::VPrint(const char* level, const char* fmt, va_list ap) {
  const auto ts = UnixNanosNow();
  std::lock_guard<std::mutex> lk(g_mu);
  std::fprintf(stderr, "ts=%lld level=%s ", static_cast<long long>(ts), level);
  std::vfprintf(stderr, fmt, ap);
  std::fprintf(stderr, "\n");
}

void Log::Info(const char* fmt, ...) {
  if (g_level.load() < 2) return;
  va_list ap;
  va_start(ap, fmt);
  VPrint("INFO", fmt, ap);
  va_end(ap);
}

void Log::Warn(const char* fmt, ...) {
  if (g_level.load() < 1) return;
  va_list ap;
  va_start(ap, fmt);
  VPrint("WARN", fmt, ap);
  va_end(ap);
}

void Log::Error(const char* fmt, ...) {
  if (g_level.load() < 0) return;
  va_list ap;
  va_start(ap, fmt);
  VPrint("ERROR", fmt, ap);
  va_end(ap);
}

}  // namespace routelab
