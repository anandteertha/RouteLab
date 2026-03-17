#pragma once

#include "config/config.h"
#include "net/flow.h"

#include <string>
#include <vector>

namespace routelab {

enum class DropReason {
  none = 0,
  parse_error,
  filter_drop,
  no_route,
  tx_error,
};

inline const char* ToString(DropReason r) {
  switch (r) {
    case DropReason::none: return "none";
    case DropReason::parse_error: return "parse_error";
    case DropReason::filter_drop: return "filter_drop";
    case DropReason::no_route: return "no_route";
    case DropReason::tx_error: return "tx_error";
  }
  return "unknown";
}

struct PolicyResult {
  bool drop = false;
  DropReason reason = DropReason::none;
  int out_if = -1;

  // Rewrites (in-place updates to packet bytes are applied by caller using these fields).
  bool rewrite_dst = false;
  uint32_t new_dst_be = 0;
};

class Policy {
 public:
  bool Load(const Config& cfg);

  // Evaluate based on destination IP (BE) and return decision.
  PolicyResult Evaluate(uint32_t dst_be) const;

  // Lookup an output interface index by tun name.
  int TunIndexByName(const std::string& name) const;

 private:
  struct Filter {
    Cidr cidr;
    bool drop = false;
  };
  struct Rewrite {
    Cidr cidr;
    uint32_t new_dst_be = 0;
  };
  struct Route {
    Cidr cidr;
    int out_if = -1;
  };

  std::vector<std::string> tun_names_;
  std::vector<Filter> filters_;
  std::vector<Rewrite> rewrites_;
  std::vector<Route> routes_;
};

}  // namespace routelab
