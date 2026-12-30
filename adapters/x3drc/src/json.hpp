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

/// The length of the well-formed UTF-8 sequence starting at `s[i]` (RFC 3629:
/// no overlong forms, no surrogates, nothing above U+10FFFF), or 0.
inline std::size_t utf8Sequence(std::string_view s, std::size_t i) {
  const unsigned char c = static_cast<unsigned char>(s[i]);
  if (c < 0x80) return 1;
  std::size_t len = 0;
  unsigned char lo = 0x80, hi = 0xBF; // the range of the second byte
  if (c >= 0xC2 && c <= 0xDF) len = 2;
  else if (c == 0xE0) len = 3, lo = 0xA0;
  else if (c == 0xED) len = 3, hi = 0x9F;
  else if (c >= 0xE1 && c <= 0xEF) len = 3;
  else if (c == 0xF0) len = 4, lo = 0x90;
  else if (c == 0xF4) len = 4, hi = 0x8F;
  else if (c >= 0xF1 && c <= 0xF3) len = 4;
  else return 0;
  if (len > s.size() - i) return 0;
  const unsigned char second = static_cast<unsigned char>(s[i + 1]);
  if (second < lo || second > hi) return 0;
  for (std::size_t k = 2; k < len; ++k)
    if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return 0;
  return len;
}

/// Whether `s` is well-formed UTF-8.
inline bool validUtf8(std::string_view s) {
  for (std::size_t i = 0; i < s.size();) {
    const std::size_t len = utf8Sequence(s, i);
    if (!len) return false;
    i += len;
  }
  return true;
}

/// `s` as a JSON string literal. Control characters are escaped and each byte
/// that does not start a well-formed UTF-8 sequence becomes U+FFFD, so the
/// output is always valid JSON text in valid UTF-8.
inline void appendQuoted(std::string &out, std::string_view s) {
  std::size_t i = 0;
  // Keys and most protocol strings can be copied in one span.
  for (; i < s.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x20 || c >= 0x80 || c == '"' || c == '\\') break;
  }
  out += '"';
  out.append(s.substr(0, i));
  static const char *hex = "0123456789abcdef";
  for (; i < s.size(); ++i) {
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
    if (const std::size_t len = utf8Sequence(s, i)) {
      out.append(s.substr(i, len));
      i += len - 1;
    } else {
      out += "\\ufffd";
    }
  }
  out += '"';
}

inline std::string quote(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 2);
  appendQuoted(out, s);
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
    member(key);
    text_ += json;
    return *this;
  }
  Obj &str(std::string_view key, std::string_view value) {
    member(key);
    appendQuoted(text_, value);
    return *this;
  }
  template <class T> Obj &num(std::string_view key, T value) { return raw(key, number(value)); }
  Obj &flag(std::string_view key, bool value) { return raw(key, boolean(value)); }
  std::string done() const { return first_ ? "{}" : text_ + "}"; }
  /// The length of done().
  std::size_t size() const { return first_ ? 2 : text_.size() + 1; }

private:
  void member(std::string_view key) {
    text_ += first_ ? '{' : ',';
    first_ = false;
    appendQuoted(text_, key);
    text_ += ':';
  }

  std::string text_;
  bool first_ = true;
};

/// Builds a JSON array element by element.
class Arr {
public:
  Arr &raw(std::string_view json) {
    text_ += first_ ? '[' : ',';
    first_ = false;
    text_ += json;
    return *this;
  }
  Arr &str(std::string_view value) {
    text_ += first_ ? '[' : ',';
    first_ = false;
    appendQuoted(text_, value);
    return *this;
  }
  std::string done() const { return first_ ? "[]" : text_ + "]"; }
  bool empty() const { return first_; }
  /// The length of done().
  std::size_t size() const { return first_ ? 2 : text_.size() + 1; }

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
