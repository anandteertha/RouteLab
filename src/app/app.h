#pragma once

#include <atomic>
#include <string>

namespace routelab {

class App {
 public:
  int Run(const std::string& config_path);
  void RequestStop();

 private:
  std::atomic<bool> stop_{false};
};

}  // namespace routelab
