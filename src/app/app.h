#pragma once

#include <atomic>
#include <string>

namespace routelab {

/** Owns the stop signal across daemon setup, run and teardown. */
class App {
 public:
  /** Load configuration, start pipeline and block until stop; returns process status. */
  int Run(const std::string& config_path);
  /** Set the lock-free stop flag for signal-triggered shutdown. */
  void RequestStop();

 private:
  std::atomic<bool> stop_{false}; ///< Shared cancellation state; never reset during a run.
};

}  // namespace routelab
