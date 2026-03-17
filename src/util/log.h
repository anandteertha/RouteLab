#pragma once

#include <cstdarg>

namespace routelab {

class Log {
 public:
  static void Init();
  static void Info(const char* fmt, ...);
  static void Warn(const char* fmt, ...);
  static void Error(const char* fmt, ...);

 private:
  static void VPrint(const char* level, const char* fmt, va_list ap);
};

}  // namespace routelab
