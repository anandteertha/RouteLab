#pragma once

#include <cstdint>

namespace routelab {

/** Wall-clock Unix nanoseconds for human-readable logs; not elapsed timing. */
int64_t UnixNanosNow();
/** Monotonic nanoseconds since an unspecified system-wide steady epoch. */
int64_t SteadyNanosNow();

}  // namespace routelab
