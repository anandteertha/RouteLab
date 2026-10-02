#include "config/config.h"

#include "net/flow.h"
#include "util/json_min.h"
#include "util/log.h"

#include <fstream>
#include <cstring>
#include <cstdint>
#include <initializer_list>
#include <sstream>
#include <limits>
#include <string_view>

namespace routelab {
namespace {

/** Read a complete startup file before any TUN side effects. */
static std::string ReadAll(const std::string& path) {
  std::ifstream f(path, std::ios::in | std::ios::binary);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

/** Preserve optional string defaults but reject a present wrong-typed value. */
static bool ReadString(const Json::Object& obj, const char* key, std::string& out) {
  const Json* value = Get(obj, key);
  if (!value) return true;
  const std::string* string = value->as_string();
  if (!string) return false;
  out = *string;
  return true;
}

/** Preserve optional Boolean defaults but reject a present wrong-typed value. */
static bool ReadBool(const Json::Object& obj, const char* key, bool& out) {
  const Json* value = Get(obj, key);
  if (!value) return true;
  const bool* boolean = value->as_bool();
  if (!boolean) return false;
  out = *boolean;
  return true;
}

/** Reject misspelled configuration keys before any side effect. */
static bool OnlyKeys(const Json::Object& obj, std::initializer_list<std::string_view> names) {
  for (const auto& [key, value] : obj) {
    (void)value;
    bool known = false;
    for (const auto name : names) if (key == name) { known = true; break; }
    if (!known) return false;
  }
  return true;
}

/** Exclude IPv4 source classes that cannot identify a lab endpoint/router. */
static bool Unicast(uint32_t ip) {
  uint8_t bytes[4];
  std::memcpy(bytes, &ip, 4);
  return bytes[0] > 0 && bytes[0] != 127 && bytes[0] < 224;
}

/** Decode TUN stanzas without opening any device. */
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
    if (!OnlyKeys(*to, {"name", "addr", "netns", "router_ip", "mtu"})) return false;
    TunConfig t;
    if (!ReadString(*to, "name", t.name) || !ReadString(*to, "addr", t.addr) ||
        !ReadString(*to, "netns", t.netns) || !ReadString(*to, "router_ip", t.router_ip)) return false;
    if (const Json* v = Get(*to, "mtu")) {
      if (!v->as_i64() || *v->as_i64() < 68 || *v->as_i64() > 65535) return false;
      t.mtu = static_cast<int>(*v->as_i64());
    }
    if (t.name.empty()) return false;
    out.push_back(std::move(t));
  }
  return true;
}

/** Decode a typed rule array; specializations enforce required fields. */
template <class T>
static bool LoadRuleArray(const Json& root, const char* key, std::vector<T>& out);

/** Decode static route stanzas for later canonical-prefix validation. */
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
    if (!OnlyKeys(*ro, {"dst_cidr", "out_tun", "next_hop"})) return false;
    RouteRule r;
    if (!ReadString(*ro, "dst_cidr", r.dst_cidr) || !ReadString(*ro, "out_tun", r.out_tun) ||
        !ReadString(*ro, "next_hop", r.next_hop)) return false;
    if (r.dst_cidr.empty() || r.out_tun.empty()) return false;
    out.push_back(std::move(r));
  }
  return true;
}

/** Decode destination filter stanzas. */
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
    if (!OnlyKeys(*ro, {"match_dst_cidr", "drop"})) return false;
    FilterRule r;
    if (!ReadString(*ro, "match_dst_cidr", r.match_dst_cidr) || !ReadBool(*ro, "drop", r.drop)) return false;
    if (r.match_dst_cidr.empty()) return false;
    out.push_back(std::move(r));
  }
  return true;
}

/** Decode legacy rewrites so startup can reject them explicitly. */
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
    if (!OnlyKeys(*ro, {"match_dst_cidr", "new_dst_ip"})) return false;
    RewriteRule r;
    if (!ReadString(*ro, "match_dst_cidr", r.match_dst_cidr) ||
        !ReadString(*ro, "new_dst_ip", r.new_dst_ip)) return false;
    if (r.match_dst_cidr.empty() || r.new_dst_ip.empty()) return false;
    out.push_back(std::move(r));
  }
  return true;
}

/** Decode bounded numeric settings and legacy thread counts without narrowing overflow. */
static bool LoadThreads(const Json& root, Config& cfg) {
  const auto* obj = root.as_object();
  if (!obj) return false;
  auto assign = [&](const char* key, int& target) {
    const Json* v = Get(*obj, key);
    if (!v) return true;
    const int64_t* integer = v->as_i64();
    if (!integer || *integer < 0 || *integer > std::numeric_limits<int>::max()) return false;
    target = static_cast<int>(*integer);
    return true;
  };
  if (!assign("rx_threads", cfg.rx_threads) || !assign("parse_threads", cfg.parse_threads) ||
      !assign("policy_threads", cfg.policy_threads) || !assign("tx_threads", cfg.tx_threads) ||
      !assign("queue_capacity", cfg.queue_capacity) || !assign("service_delay_us", cfg.service_delay_us)) return false;
  if (!ReadString(*obj, "queue_policy", cfg.queue_policy) ||
      !ReadString(*obj, "control_socket_path", cfg.control_socket_path)) return false;
  return true;
}

}  // namespace

bool Config::Load(const std::string& path) {
  *this = Config{};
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
  if (tuns.empty() || tuns.size() > 16 || queue_capacity <= 0 || queue_capacity > 1000000 ||
      (queue_policy != "drop_new" && queue_policy != "wait") || service_delay_us < 0 ||
      service_delay_us > 1000000 || rx_threads != 1 || parse_threads != 1 ||
      policy_threads != 1 || tx_threads != 1 || !rewrites.empty()) return false;
  for (const auto& t : tuns) {
    if (t.mtu < 68 || t.mtu > 65535) return false;
    if (!t.addr.empty()) {
      const auto slash = t.addr.find('/');
      uint32_t ip;
      if (slash == std::string::npos || !ParseIp4(t.addr.substr(0, slash), &ip) || !Unicast(ip)) return false;
      Cidr prefix;
      if (!ParseCidr("0.0.0.0/" + t.addr.substr(slash + 1), &prefix)) return false;
    }
    if (!t.router_ip.empty()) { uint32_t ip; if (!ParseIp4(t.router_ip, &ip) || !Unicast(ip)) return false; }
    for (const auto& other : tuns) if (&t != &other && t.name == other.name) return false;
  }
  const auto* root = r.value.as_object();
  if (!root || !OnlyKeys(*root, {"tuns", "routes", "filters", "rewrites", "rx_threads",
    "parse_threads", "policy_threads", "tx_threads", "queue_capacity", "queue_policy",
    "service_delay_us", "control_socket_path"})) return false;
  return true;
}

}  // namespace routelab
