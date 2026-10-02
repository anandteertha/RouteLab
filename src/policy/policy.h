#pragma once

#include "config/config.h"
#include "net/flow.h"

#include <string>
#include <vector>

namespace routelab {

/** Stable decision reason for a rejected original datagram. */
enum class DropReason {
  none = 0, ///< Accepted by policy.
  parse_error, ///< Invalid or unsupported IPv4 format.
  filter_drop, ///< Matched explicit destination filter.
  no_route, ///< No matching destination prefix.
  tx_error, ///< Egress write failed or was short.
};

/** Return a stable human-readable reason token. */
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

/** Immutable result from destination-only policy evaluation. */
struct PolicyResult {
  bool drop = false; ///< True means no egress write of the original.
  DropReason reason = DropReason::none; ///< Reason when drop is true.
  int out_if = -1; ///< Index into Config::tuns on accepted results.

};

/** Compiled static filters and longest-prefix routes; read-only after Load. */
class Policy {
 public:
  /** Validate names/prefixes and compile routes; false on unsupported rewrite. */
  bool Load(const Config& cfg);

  /** Evaluate destination in in_addr byte representation. Thread-safe after Load. */
  PolicyResult Evaluate(uint32_t dst_be) const;

  /** Resolve configured egress name, returning -1 if absent. */
  int TunIndexByName(const std::string& name) const;

 private:
  /** Compiled destination filter entry. */
  struct Filter {
    Cidr cidr; ///< Canonical match prefix.
    bool drop = false; ///< True suppresses original silently.
  };
  /** Compiled destination route entry. */
  struct Route {
    Cidr cidr; ///< Canonical route prefix.
    int out_if = -1; ///< Config::tuns index.
  };

  std::vector<std::string> tun_names_; ///< Egress index lookup names.
  std::vector<Filter> filters_; ///< Filters in config order.
  std::vector<Route> routes_; ///< Descending prefix length for first-match lookup.
};

}  // namespace routelab
