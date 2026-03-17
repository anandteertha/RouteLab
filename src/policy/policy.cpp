#include "policy/policy.h"

#include "util/log.h"

#include <algorithm>

namespace routelab {

int Policy::TunIndexByName(const std::string& name) const {
  for (size_t i = 0; i < tun_names_.size(); i++) {
    if (tun_names_[i] == name) return static_cast<int>(i);
  }
  return -1;
}

bool Policy::Load(const Config& cfg) {
  tun_names_.clear();
  filters_.clear();
  rewrites_.clear();
  routes_.clear();

  for (const auto& t : cfg.tuns) tun_names_.push_back(t.name);

  for (const auto& f : cfg.filters) {
    Filter x;
    if (!ParseCidr(f.match_dst_cidr, &x.cidr)) return false;
    x.drop = f.drop;
    filters_.push_back(x);
  }

  for (const auto& rw : cfg.rewrites) {
    Rewrite x;
    if (!ParseCidr(rw.match_dst_cidr, &x.cidr)) return false;
    if (!ParseIp4(rw.new_dst_ip, &x.new_dst_be)) return false;
    rewrites_.push_back(x);
  }

  for (const auto& rr : cfg.routes) {
    Route x;
    if (!ParseCidr(rr.dst_cidr, &x.cidr)) return false;
    x.out_if = TunIndexByName(rr.out_tun);
    if (x.out_if < 0) {
      Log::Error("event=bad_route out_tun=\"%s\"", rr.out_tun.c_str());
      return false;
    }
    routes_.push_back(x);
  }

  // Sort routes by prefix desc for longest-prefix match.
  std::sort(routes_.begin(), routes_.end(),
            [](const Route& a, const Route& b) { return a.cidr.prefix > b.cidr.prefix; });

  Log::Info("event=policy_loaded tuns=%llu routes=%llu filters=%llu rewrites=%llu",
            static_cast<unsigned long long>(tun_names_.size()),
            static_cast<unsigned long long>(routes_.size()),
            static_cast<unsigned long long>(filters_.size()),
            static_cast<unsigned long long>(rewrites_.size()));
  return true;
}

PolicyResult Policy::Evaluate(uint32_t dst_be) const {
  PolicyResult r;

  for (const auto& f : filters_) {
    if (f.cidr.Match(dst_be) && f.drop) {
      r.drop = true;
      r.reason = DropReason::filter_drop;
      return r;
    }
  }

  for (const auto& w : rewrites_) {
    if (w.cidr.Match(dst_be)) {
      r.rewrite_dst = true;
      r.new_dst_be = w.new_dst_be;
      // continue to route selection based on possibly rewritten destination
      dst_be = w.new_dst_be;
      break;
    }
  }

  for (const auto& rt : routes_) {
    if (rt.cidr.Match(dst_be)) {
      r.out_if = rt.out_if;
      return r;
    }
  }

  r.drop = true;
  r.reason = DropReason::no_route;
  return r;
}

}  // namespace routelab
