#include "config/config.h"

#include "util/json_min.h"
#include "util/log.h"

#include <fstream>
#include <sstream>

namespace routelab {
namespace {

static std::string ReadAll(const std::string& path) {
  std::ifstream f(path, std::ios::in | std::ios::binary);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static bool LoadTunArray(const Json& root, std::vector<TunConfig>& out) {
  const auto* obj = root.as_object();
  if (!obj) return false;
  const Json* jt = Get(*obj, "tuns");
  if (!jt) return true;
  const auto* arr = jt->as_array();
  if (!arr) return false;
  for (const auto& el : *arr) {
    const auto* to = el.as_object();
    if (!to) return false;
    TunConfig t;
    if (auto v = GetString(*to, "name")) t.name = *v;
    if (auto v = GetString(*to, "addr")) t.addr = *v;
    if (auto v = GetI64(*to, "mtu")) t.mtu = static_cast<int>(*v);
    if (t.name.empty()) return false;
    out.push_back(std::move(t));
  }
  return true;
}

template <class T>
static bool LoadRuleArray(const Json& root, const char* key, std::vector<T>& out);

template <>
bool LoadRuleArray<RouteRule>(const Json& root, const char* key, std::vector<RouteRule>& out) {
  const auto* obj = root.as_object();
  if (!obj) return false;
  const Json* jr = Get(*obj, key);
  if (!jr) return true;
  const auto* arr = jr->as_array();
  if (!arr) return false;
  for (const auto& el : *arr) {
    const auto* ro = el.as_object();
    if (!ro) return false;
    RouteRule r;
    if (auto v = GetString(*ro, "dst_cidr")) r.dst_cidr = *v;
    if (auto v = GetString(*ro, "out_tun")) r.out_tun = *v;
    if (auto v = GetString(*ro, "next_hop")) r.next_hop = *v;
    if (r.dst_cidr.empty() || r.out_tun.empty()) return false;
    out.push_back(std::move(r));
  }
  return true;
}

template <>
bool LoadRuleArray<FilterRule>(const Json& root, const char* key, std::vector<FilterRule>& out) {
  const auto* obj = root.as_object();
  if (!obj) return false;
  const Json* jr = Get(*obj, key);
  if (!jr) return true;
  const auto* arr = jr->as_array();
  if (!arr) return false;
  for (const auto& el : *arr) {
    const auto* ro = el.as_object();
    if (!ro) return false;
    FilterRule r;
    if (auto v = GetString(*ro, "match_dst_cidr")) r.match_dst_cidr = *v;
    if (auto v = GetBool(*ro, "drop")) r.drop = *v;
    if (r.match_dst_cidr.empty()) return false;
    out.push_back(std::move(r));
  }
  return true;
}

template <>
bool LoadRuleArray<RewriteRule>(const Json& root, const char* key, std::vector<RewriteRule>& out) {
  const auto* obj = root.as_object();
  if (!obj) return false;
  const Json* jr = Get(*obj, key);
  if (!jr) return true;
  const auto* arr = jr->as_array();
  if (!arr) return false;
  for (const auto& el : *arr) {
    const auto* ro = el.as_object();
    if (!ro) return false;
    RewriteRule r;
    if (auto v = GetString(*ro, "match_dst_cidr")) r.match_dst_cidr = *v;
    if (auto v = GetString(*ro, "new_dst_ip")) r.new_dst_ip = *v;
    if (r.match_dst_cidr.empty() || r.new_dst_ip.empty()) return false;
    out.push_back(std::move(r));
  }
  return true;
}

static bool LoadThreads(const Json& root, Config& cfg) {
  const auto* obj = root.as_object();
  if (!obj) return false;
  if (auto v = GetI64(*obj, "rx_threads")) cfg.rx_threads = static_cast<int>(*v);
  if (auto v = GetI64(*obj, "parse_threads")) cfg.parse_threads = static_cast<int>(*v);
  if (auto v = GetI64(*obj, "policy_threads")) cfg.policy_threads = static_cast<int>(*v);
  if (auto v = GetI64(*obj, "tx_threads")) cfg.tx_threads = static_cast<int>(*v);
  if (auto v = GetI64(*obj, "queue_capacity")) cfg.queue_capacity = static_cast<int>(*v);
  if (auto v = GetString(*obj, "control_socket_path")) cfg.control_socket_path = *v;
  return true;
}

}  // namespace

bool Config::Load(const std::string& path) {
  auto s = ReadAll(path);
  if (s.empty()) {
    Log::Error("event=config_read_failed path=\"%s\"", path.c_str());
    return false;
  }
  auto r = ParseJson(s);
  if (!r) {
    Log::Error("event=config_parse_failed offset=%llu err=\"%s\"",
               static_cast<unsigned long long>(r.error_offset), r.error.c_str());
    return false;
  }
  if (!LoadTunArray(r.value, tuns)) return false;
  if (!LoadRuleArray<RouteRule>(r.value, "routes", routes)) return false;
  if (!LoadRuleArray<FilterRule>(r.value, "filters", filters)) return false;
  if (!LoadRuleArray<RewriteRule>(r.value, "rewrites", rewrites)) return false;
  if (!LoadThreads(r.value, *this)) return false;
  if (queue_capacity <= 0) queue_capacity = 1024;
  return true;
}

}  // namespace routelab
