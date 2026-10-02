#pragma once

#include <cstdarg>

namespace routelab {

/** Synchronous stderr logger guarded by a process-wide mutex. */
class Log {
 public:
  /** Read ROUTELAB_LOG_LEVEL (info/warn/error/off) before worker threads start. */
  static void Init();
  /** Emit an informational printf-style event outside hot path. */
  static void Info(const char* fmt, ...);
  /** Emit a warning printf-style event outside hot path. */
  static void Warn(const char* fmt, ...);
  /** Emit an error printf-style event outside hot path. */
  static void Error(const char* fmt, ...);

 private:
  /** Serialize level, wall-clock timestamp and formatted payload. */
  static void VPrint(const char* level, const char* fmt, va_list ap);
};

}  // namespace routelab
