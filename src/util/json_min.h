#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace routelab {

struct Json {
  using Object = std::map<std::string, Json>;
  using Array = std::vector<Json>;
  using Value = std::variant<std::nullptr_t, bool, int64_t, double, std::string, Object, Array>;
  Value v;

  bool is_object() const;
  bool is_array() const;
  const Object* as_object() const;
  const Array* as_array() const;
  const std::string* as_string() const;
  const int64_t* as_i64() const;
  const bool* as_bool() const;
};

struct JsonParseResult {
  Json value;
  std::string error;
  size_t error_offset = 0;
  explicit operator bool() const { return error.empty(); }
};

JsonParseResult ParseJson(const std::string& s);

// Convenience helpers
std::optional<std::string> GetString(const Json::Object& obj, const std::string& key);
std::optional<int64_t> GetI64(const Json::Object& obj, const std::string& key);
std::optional<bool> GetBool(const Json::Object& obj, const std::string& key);
const Json* Get(const Json::Object& obj, const std::string& key);

}  // namespace routelab
