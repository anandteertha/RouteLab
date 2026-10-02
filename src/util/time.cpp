#include "util/time.h"

#include <chrono>

namespace routelab {

int64_t UnixNanosNow() {
  using namespace std::chrono;
  return duration_cast<nanoseconds>(system_clock::now().time_since_epoch()).count();
}
int64_t SteadyNanosNow() {
  using namespace std::chrono;
  return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace routelab
