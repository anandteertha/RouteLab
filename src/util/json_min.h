#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace routelab {

/** Dependency-free JSON value for startup configuration only. */
struct Json {
  using Object = std::map<std::string, Json>; ///< String-keyed members with duplicate rejection.
  using Array = std::vector<Json>; ///< Ordered JSON elements.
  using Value = std::variant<std::nullptr_t, bool, int64_t, double, std::string, Object, Array>; ///< Supported JSON forms.
  Value v; ///< Active parsed form; not shared across threads.

  /** Check for an object without throwing. */
  bool is_object() const;
  /** Check for an array without throwing. */
  bool is_array() const;
  /** Borrow object or return null for another value type. */
  const Object* as_object() const;
  /** Borrow array or return null for another value type. */
  const Array* as_array() const;
  /** Borrow string or return null for another value type. */
  const std::string* as_string() const;
  /** Borrow integer or return null for another value type. */
  const int64_t* as_i64() const;
  /** Borrow boolean or return null for another value type. */
  const bool* as_bool() const;
};

/** Parsed value or first syntax error with byte offset. */
struct JsonParseResult {
  Json value; ///< Valid only when error is empty.
  std::string error; ///< Nonempty description on failure.
  size_t error_offset = 0; ///< Approximate offending input byte offset.
  /** True when parsing completed without a syntax error. */
  explicit operator bool() const { return error.empty(); }
};

/** Parse one whole JSON text, rejecting duplicate keys and excessive nesting. */
JsonParseResult ParseJson(const std::string& s);

/** Read optional string member; nullopt on absent or wrong type. */
std::optional<std::string> GetString(const Json::Object& obj, const std::string& key);
/** Read optional signed integer member; nullopt on absent or wrong type. */
std::optional<int64_t> GetI64(const Json::Object& obj, const std::string& key);
/** Read optional boolean member; nullopt on absent or wrong type. */
std::optional<bool> GetBool(const Json::Object& obj, const std::string& key);
/** Borrow raw member; null if absent. */
const Json* Get(const Json::Object& obj, const std::string& key);

}  // namespace routelab
