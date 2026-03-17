#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace routelab {

struct RouteRule {
  std::string dst_cidr;   // e.g. "10.0.0.0/24" or "0.0.0.0/0"
  std::string out_tun;    // output interface name (tun device opened by daemon)
  std::string next_hop;   // optional IPv4 next hop (for future)
};

struct RewriteRule {
  std::string match_dst_cidr;
  std::string new_dst_ip;  // IPv4 dotted quad
};

struct FilterRule {
  std::string match_dst_cidr;
  bool drop = false;
};

struct TunConfig {
  std::string name;   // e.g. "rl0"
  std::string addr;   // e.g. "10.10.0.1/24"
  int mtu = 1500;
};

struct Config {
  std::vector<TunConfig> tuns;
  std::vector<RouteRule> routes;
  std::vector<FilterRule> filters;
  std::vector<RewriteRule> rewrites;

  int rx_threads = 1;
  int parse_threads = 1;
  int policy_threads = 1;
  int tx_threads = 1;

  int queue_capacity = 4096;
  std::string control_socket_path = "/tmp/routelab.sock";

  bool Load(const std::string& path);
};

}  // namespace routelab
