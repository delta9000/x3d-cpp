// JSON text for the X3DRC wire: parsing through the runtime's JsonLite and a
// small writer. Numbers are written in the shortest form that round-trips.
#ifndef X3DRC_JSON_HPP
#define X3DRC_JSON_HPP

#include "JsonLite.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace x3d::x3drc {

using JsonValue = x3d::json::Value;
using JsonType = x3d::json::Type;

/// `s` as a JSON string literal. Control characters and non-ASCII bytes that
/// are not valid UTF-8 are escaped so the output is always valid JSON text.
inline std::string quote(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 2);
  out += '"';
  static const char *hex = "0123456789abcdef";
  for (std::size_t i = 0; i < s.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    switch (c) {
    case '"': out += "\\\""; continue;
    case '\\': out += "\\\\"; continue;
    case '\n': out += "\\n"; continue;
    case '\r': out += "\\r"; continue;
    case '\t': out += "\\t"; continue;
    case '\b': out += "\\b"; continue;
    case '\f': out += "\\f"; continue;
    default: break;
    }
    if (c < 0x20) {
      out += "\\u00";
      out += hex[c >> 4];
      out += hex[c & 15];
      continue;
    }
    if (c < 0x80) {
      out += static_cast<char>(c);
      continue;
    }
    // Copy a well-formed UTF-8 sequence; replace a malformed byte with U+FFFD.
    const int len = c >= 0xF0 && c <= 0xF4 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
    bool ok = len > 0 && i + len <= s.size();
    for (int k = 1; ok && k < len; ++k)
      ok = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
    if (ok) {
      out.append(s.substr(i, len));
      i += len - 1;
    } else {
      out += "\\ufffd";
    }
  }
  out += '"';
  return out;
}

/// A finite number in the shortest round-trip form; non-finite values as the
/// strings "NaN", "Infinity" and "-Infinity".
template <class T> std::string number(T v) {
  if constexpr (std::is_floating_point_v<T>) {
    if (std::isnan(v)) return "\"NaN\"";
    if (std::isinf(v)) return v > 0 ? "\"Infinity\"" : "\"-Infinity\"";
    if (v == 0) return std::signbit(v) ? "-0" : "0";
  }
  char buf[64];
  auto r = std::to_chars(buf, buf + sizeof buf, v);
  return std::string(buf, r.ptr);
}

inline std::string boolean(bool b) { return b ? "true" : "false"; }

/// Builds a JSON object member by member: `Obj o; o.add("a", "1"); o.str()`.
class Obj {
public:
  Obj &raw(std::string_view key, std::string_view json) {
    text_ += first_ ? "{" : ",";
    first_ = false;
    text_ += quote(key);
    text_ += ':';
    text_ += json;
    return *this;
  }
  Obj &str(std::string_view key, std::string_view value) { return raw(key, quote(value)); }
  template <class T> Obj &num(std::string_view key, T value) { return raw(key, number(value)); }
  Obj &flag(std::string_view key, bool value) { return raw(key, boolean(value)); }
  std::string done() const { return first_ ? "{}" : text_ + "}"; }

private:
  std::string text_;
  bool first_ = true;
};

/// Builds a JSON array element by element.
class Arr {
public:
  Arr &raw(std::string_view json) {
    text_ += first_ ? "[" : ",";
    first_ = false;
    text_ += json;
    return *this;
  }
  Arr &str(std::string_view value) { return raw(quote(value)); }
  std::string done() const { return first_ ? "[]" : text_ + "]"; }
  bool empty() const { return first_; }

private:
  std::string text_;
  bool first_ = true;
};

/// The JSON Pointer token for an array index or object key.
inline std::string pointerToken(std::string_view key) {
  std::string out = "/";
  for (char c : key) {
    if (c == '~') out += "~0";
    else if (c == '/') out += "~1";
    else out += c;
  }
  return out;
}
inline std::string pointerToken(std::size_t index) { return "/" + std::to_string(index); }

} // namespace x3d::x3drc

#endif // X3DRC_JSON_HPP
