#include "util/json_min.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace routelab {
namespace {

/** Cursor over one immutable JSON text; recursion is capped at 64 containers. */
struct P {
  const char* s; ///< Borrowed input bytes.
  size_t n; ///< Input size in bytes.
  size_t i = 0; ///< Current byte offset, at most n after valid token reads.
  unsigned depth = 0; ///< Nested arrays/objects on current parse path.

  /** Inspect next byte, yielding a sentinel at end. */
  char peek() const { return i < n ? s[i] : '\0'; }
  /** Consume one byte, yielding a sentinel at end. */
  char get() { return i < n ? s[i++] : '\0'; }
  /** Skip ASCII JSON whitespace before another token. */
  void ws() {
    while (i < n && std::isspace(static_cast<unsigned char>(s[i]))) i++;
  }
};

/** Construct a first-error result at the current byte offset. */
static JsonParseResult err(P& p, const char* msg) {
  JsonParseResult r;
  r.error = msg;
  r.error_offset = p.i;
  return r;
}

/** Recursively dispatch one JSON value. */
static JsonParseResult parse_value(P& p);

/** Decode quoted bytes and supported escapes; reject raw controls. */
static JsonParseResult parse_string(P& p) {
  if (p.get() != '"') return err(p, "expected string");
  std::string out;
  while (true) {
    if (p.i >= p.n) return err(p, "unterminated string");
    char c = p.get();
    if (c == '"') break;
    if (c == '\\') {
      if (p.i >= p.n) return err(p, "bad escape");
      char e = p.get();
      switch (e) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        default: return err(p, "unsupported escape");
      }
    } else {
      if (static_cast<unsigned char>(c) < 0x20) return err(p, "control character in string");
      out.push_back(c);
    }
  }
  JsonParseResult r;
  r.value.v = std::move(out);
  return r;
}

/** Decode a finite token into signed integer or floating JSON variant. */
static JsonParseResult parse_number(P& p) {
  size_t start = p.i;
  if (p.peek() == '-') p.get();
  bool is_float = false;
  if (p.peek() == '0') {
    p.get();
    if (std::isdigit(static_cast<unsigned char>(p.peek()))) return err(p, "leading zero");
  } else {
    if (!std::isdigit(static_cast<unsigned char>(p.peek()))) return err(p, "expected digit");
    while (std::isdigit(static_cast<unsigned char>(p.peek()))) p.get();
  }
  if (p.peek() == '.') {
    is_float = true;
    p.get();
    if (!std::isdigit(static_cast<unsigned char>(p.peek()))) return err(p, "expected fraction digit");
    while (std::isdigit(static_cast<unsigned char>(p.peek()))) p.get();
  }
  if (p.peek() == 'e' || p.peek() == 'E') {
    is_float = true;
    p.get();
    if (p.peek() == '+' || p.peek() == '-') p.get();
    if (!std::isdigit(static_cast<unsigned char>(p.peek()))) return err(p, "expected exponent digit");
    while (std::isdigit(static_cast<unsigned char>(p.peek()))) p.get();
  }

  std::string_view sv(p.s + start, p.i - start);
  JsonParseResult r;
  if (!is_float) {
    int64_t v = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), v);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) return err(p, "bad integer");
    r.value.v = v;
    return r;
  }
  // Fallback to strtod for simplicity (we don't need perfect JSON numeric fidelity here).
  std::string tmp(sv);
  char* end = nullptr;
  double dv = std::strtod(tmp.c_str(), &end);
  if (!end || *end != '\0' || !std::isfinite(dv)) return err(p, "bad float");
  r.value.v = dv;
  return r;
}

/** Consume an exact JSON literal at the current cursor, if present. */
static bool match_kw(P& p, const char* kw) {
  size_t j = 0;
  while (kw[j]) {
    if (p.i + j >= p.n || p.s[p.i + j] != kw[j]) return false;
    j++;
  }
  p.i += j;
  return true;
}

/** Parse an ordered array and enforce the nesting cap. */
static JsonParseResult parse_array(P& p) {
  if (++p.depth > 64) return err(p, "nesting too deep");
  if (p.get() != '[') return err(p, "expected '['");
  Json::Array arr;
  p.ws();
  if (p.peek() == ']') {
    p.get();
    JsonParseResult r;
    r.value.v = std::move(arr);
    --p.depth;
    return r;
  }
  while (true) {
    p.ws();
    auto v = parse_value(p);
    if (!v) return v;
    arr.push_back(std::move(v.value));
    p.ws();
    char c = p.get();
    if (c == ']') break;
    if (c != ',') return err(p, "expected ',' or ']'");
  }
  JsonParseResult r;
  r.value.v = std::move(arr);
  --p.depth;
  return r;
}

/** Parse object members, rejecting duplicate names and excess nesting. */
static JsonParseResult parse_object(P& p) {
  if (++p.depth > 64) return err(p, "nesting too deep");
  if (p.get() != '{') return err(p, "expected '{'");
  Json::Object obj;
  p.ws();
  if (p.peek() == '}') {
    p.get();
    JsonParseResult r;
    r.value.v = std::move(obj);
    --p.depth;
    return r;
  }
  while (true) {
    p.ws();
    if (p.peek() != '"') return err(p, "expected object key string");
    auto k = parse_string(p);
    if (!k) return k;
    p.ws();
    if (p.get() != ':') return err(p, "expected ':'");
    p.ws();
    auto v = parse_value(p);
    if (!v) return v;
    if (!obj.emplace(std::get<std::string>(k.value.v), std::move(v.value)).second)
      return err(p, "duplicate key");
    p.ws();
    char c = p.get();
    if (c == '}') break;
    if (c != ',') return err(p, "expected ',' or '}'");
  }
  JsonParseResult r;
  r.value.v = std::move(obj);
  --p.depth;
  return r;
}

/** Select a parser after whitespace and require a known JSON token. */
static JsonParseResult parse_value(P& p) {
  p.ws();
  char c = p.peek();
  if (c == '"') return parse_string(p);
  if (c == '{') return parse_object(p);
  if (c == '[') return parse_array(p);
  if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parse_number(p);
  if (match_kw(p, "true")) {
    JsonParseResult r;
    r.value.v = true;
    return r;
  }
  if (match_kw(p, "false")) {
    JsonParseResult r;
    r.value.v = false;
    return r;
  }
  if (match_kw(p, "null")) {
    JsonParseResult r;
    r.value.v = nullptr;
    return r;
  }
  return err(p, "unexpected token");
}

}  // namespace

bool Json::is_object() const { return std::holds_alternative<Object>(v); }
bool Json::is_array() const { return std::holds_alternative<Array>(v); }
const Json::Object* Json::as_object() const { return std::get_if<Object>(&v); }
const Json::Array* Json::as_array() const { return std::get_if<Array>(&v); }
const std::string* Json::as_string() const { return std::get_if<std::string>(&v); }
const int64_t* Json::as_i64() const { return std::get_if<int64_t>(&v); }
const bool* Json::as_bool() const { return std::get_if<bool>(&v); }

JsonParseResult ParseJson(const std::string& s) {
  P p{s.data(), s.size(), 0};
  auto r = parse_value(p);
  if (!r) return r;
  p.ws();
  if (p.i != p.n) return err(p, "trailing characters");
  return r;
}

const Json* Get(const Json::Object& obj, const std::string& key) {
  auto it = obj.find(key);
  if (it == obj.end()) return nullptr;
  return &it->second;
}

std::optional<std::string> GetString(const Json::Object& obj, const std::string& key) {
  const Json* v = Get(obj, key);
  if (!v) return std::nullopt;
  if (auto s = v->as_string()) return *s;
  return std::nullopt;
}

std::optional<int64_t> GetI64(const Json::Object& obj, const std::string& key) {
  const Json* v = Get(obj, key);
  if (!v) return std::nullopt;
  if (auto i = v->as_i64()) return *i;
  return std::nullopt;
}

std::optional<bool> GetBool(const Json::Object& obj, const std::string& key) {
  const Json* v = Get(obj, key);
  if (!v) return std::nullopt;
  if (auto b = v->as_bool()) return *b;
  return std::nullopt;
}

}  // namespace routelab
