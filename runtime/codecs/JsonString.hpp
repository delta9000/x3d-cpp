// JSON string literals shared by the JSON writer and Classic metadata comments.
#ifndef X3D_CODECS_JSON_STRING_HPP
#define X3D_CODECS_JSON_STRING_HPP

#include "Utf8.hpp"

#include <cstdio>
#include <string>

namespace x3d::json {
/// A JSON string literal for `s`: quotes, backslashes and C0 controls are
/// escaped, and each malformed UTF-8 byte becomes U+FFFD.
inline std::string quote(const std::string &text) {
  const bool malformed = x3d::codec::utf8::firstInvalid(text) != std::string::npos;
  const std::string cleaned = malformed ? x3d::codec::utf8::sanitize(text) : std::string();
  const std::string &s = malformed ? cleaned : text;
  std::string out = "\"";
  for (char c : s) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\t':
      out += "\\t";
      break;
    case '\r':
      out += "\\r";
      break;
    default:
      if (static_cast<unsigned char>(c) < 0x20) {
        // RFC 8259 requires escaping control characters below U+0020.
        char buf[8];
        std::snprintf(buf, sizeof buf, "\\u%04x",
                      static_cast<unsigned>(static_cast<unsigned char>(c)));
        out += buf;
      } else {
        out += c;
      }
      break;
    }
  }
  out += "\"";
  return out;
}

} // namespace x3d::json
#endif
