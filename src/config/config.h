#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace routelab {

/** Static IPv4 destination prefix to egress TUN mapping. */
struct RouteRule {
  std::string dst_cidr; ///< Canonical IPv4 prefix, such as 10.0.0.0/24.
  std::string out_tun; ///< Configured TUN name used as egress.
  std::string next_hop; ///< Reserved; nonempty values fail policy load.
};

/** Unsupported destination-rewrite stanza retained to reject old configs. */
struct RewriteRule {
  std::string match_dst_cidr; ///< Destination match prefix.
  std::string new_dst_ip; ///< Requested rewrite address; not implemented.
};

/** Destination filter evaluated before route selection. */
struct FilterRule {
  std::string match_dst_cidr; ///< Canonical IPv4 destination prefix.
  bool drop = false; ///< True discards matching datagrams without ICMP.
};

/** TUN setup in one existing namespace; descriptor remains with daemon. */
struct TunConfig {
  std::string name; ///< Short unique Linux interface name.
  std::string addr; ///< Endpoint TUN address in CIDR syntax.
  std::string netns; ///< Existing netns name, or empty for current namespace.
  std::string router_ip; ///< ICMP source on ingress; blank suppresses errors.
  int mtu = 1500; ///< Egress IP datagram MTU in bytes.
};

/** Startup-only immutable configuration after Load returns successfully. */
struct Config {
  std::vector<TunConfig> tuns; ///< At least one endpoint TUN.
  std::vector<RouteRule> routes; ///< Static longest-prefix route entries.
  std::vector<FilterRule> filters; ///< Ordered destination drops.
  std::vector<RewriteRule> rewrites; ///< Must remain empty in supported scope.

  int rx_threads = 1; ///< Legacy field; must equal one (readers are per TUN).
  int parse_threads = 1; ///< Legacy field; must equal one.
  int policy_threads = 1; ///< Legacy field; must equal one.
  int tx_threads = 1; ///< Legacy field; must equal one.

  int queue_capacity = 4096; ///< Maximum owned packets waiting for worker.
  std::string queue_policy = "drop_new"; ///< Full queue behavior: drop_new or wait.
  int service_delay_us = 0; ///< Artificial per-packet worker delay for experiments.
  std::string control_socket_path = "/tmp/routelab.sock"; ///< Exclusive UNIX socket path.

  /** Parse and validate one JSON file, replacing prior contents; false on error. */
  bool Load(const std::string& path);
};

}  // namespace routelab
