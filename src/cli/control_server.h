#pragma once

#include "config/config.h"
#include "pipeline/pipeline.h"
#include "policy/policy.h"

#include <atomic>
#include <memory>
#include <string>

namespace routelab {

class ControlServer {
 public:
  ControlServer(const std::string& sock_path, const Config& cfg, const Policy& policy,
                const Telemetry& tel, const FlowTable& flows, std::atomic<bool>& stop_flag);
  ~ControlServer();

  bool Start();
  void Stop();

 private:
  void ThreadMain();
  std::string HandleCommand(const std::string& line);

  std::string sock_path_;
  const Config& cfg_;
  const Policy& policy_;
  const Telemetry& tel_;
  const FlowTable& flows_;
  std::atomic<bool>& stop_;

  std::thread th_;
  int listen_fd_ = -1;
};

}  // namespace routelab
