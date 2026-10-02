#pragma once

#include "config/config.h"
#include "pipeline/pipeline.h"
#include "policy/policy.h"

#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace routelab {

/** One-request-per-connection UNIX control endpoint with bounded polls. */
class ControlServer {
 public:
  /** Borrow immutable config/policy and thread-safe telemetry for server lifetime. */
  ControlServer(const std::string& sock_path, const Config& cfg, const Policy& policy,
                const Telemetry& tel, const FlowTable& flows, std::atomic<bool>& stop_flag);
  /** Stop and reclaim the server's own socket if started. */
  ~ControlServer();

  /** Bind exclusively and launch thread; false leaves no listening thread. */
  bool Start();
  /** Cancel bounded polls and join; safe to call more than once. */
  void Stop();

 private:
  /** Poll listener and one client at a time until either stop flag is set. */
  void ThreadMain();
  /** Format a bounded read-only query response; unknown commands return an error. */
  std::string HandleCommand(const std::string& line);

  std::string sock_path_; ///< Path owned only after successful bind.
  const Config& cfg_; ///< Borrowed startup configuration.
  const Policy& policy_; ///< Borrowed immutable route policy.
  const Telemetry& tel_; ///< Borrowed atomic counters and protected histograms.
  const FlowTable& flows_; ///< Borrowed lock-sharded flow accounting.
  std::atomic<bool>& stop_; ///< Borrowed application cancellation flag.
  std::atomic<bool> stopping_{false}; ///< Local cancellation for Stop.

  std::thread th_; ///< Sole accept/read loop.
  int listen_fd_ = -1; ///< Descriptor closed after thread joins.
  bool bound_ = false; ///< Guards unlink of path actually owned.
};

}  // namespace routelab
