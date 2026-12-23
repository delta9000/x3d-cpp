// OpaqueValue.hpp — field values of an unknown node type (runtime::UnknownNode)
// across encodings. The node keeps each authored value as XML attribute text;
// with no field type to go by, a value is read as a run of atoms: bare tokens
// (numbers and booleans) or quoted strings, either a single value or a list.
// This header converts that shape to and from XML attribute text, ClassicVRML
// value text and JSON, so an unknown node survives every encoding pair.
// namespace x3d::codec::opaque.
#ifndef X3D_CODECS_OPAQUE_VALUE_HPP
#define X3D_CODECS_OPAQUE_VALUE_HPP

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::codec::opaque {

struct Atom {
  std::string text; // unescaped
  bool quoted = false;
};

/// One authored value. `list` is true for a value written as a list (an
/// MFString in XML, a bracketed Classic list, a JSON array); several bare atoms
/// without brackets (a vector) are not a list.
struct Value {
  std::vector<Atom> atoms;
  bool list = false;
};

inline bool isBool(std::string_view t) {
  return t == "true" || t == "false" || t == "TRUE" || t == "FALSE";
}

/// A number in X3D's lexical forms: decimal, exponent, or 0x hex.
inline bool isNumber(std::string_view t) {
  // strtod also takes inf and nan, signed or not; no encoding writes those.
  const std::size_t first = !t.empty() && (t[0] == '-' || t[0] == '+') ? 1 : 0;
  if (first >= t.size() || (t[first] != '.' && !std::isdigit(static_cast<unsigned char>(t[first]))))
    return false;
  const std::string s(t);
  char *end = nullptr;
  if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    std::strtoul(s.c_str(), &end, 16);
  } else {
    std::strtod(s.c_str(), &end);
  }
  return end == s.c_str() + s.size();
}

inline bool isBareToken(std::string_view t) { return isNumber(t) || isBool(t); }

/// A strict JSON number lexeme (no '+', no leading '.', no hex).
inline bool isJsonNumber(std::string_view t) {
  std::size_t i = 0;
  if (i < t.size() && t[i] == '-') ++i;
  if (i >= t.size() || !std::isdigit(static_cast<unsigned char>(t[i]))) return false;
  if (t[i] == '0' && i + 1 < t.size() && std::isdigit(static_cast<unsigned char>(t[i + 1])))
    return false;
  while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) ++i;
  if (i < t.size() && t[i] == '.') {
    ++i;
    if (i >= t.size() || !std::isdigit(static_cast<unsigned char>(t[i]))) return false;
    while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) ++i;
  }
  if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
    ++i;
    if (i < t.size() && (t[i] == '+' || t[i] == '-')) ++i;
    if (i >= t.size() || !std::isdigit(static_cast<unsigned char>(t[i]))) return false;
    while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) ++i;
  }
  return i == t.size();
}

/// `"a" "b"` string-list syntax shared by XML MFString text and Classic.
inline std::string quote(std::string_view s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out + '"';
}

/// Read XML attribute text. Text that starts with a quote is a string list;
/// text made only of numbers and booleans is bare atoms; anything else is one
/// string.
inline Value fromWire(std::string_view wire) {
  const auto isSep = [](char c) {
    return c == ',' || std::isspace(static_cast<unsigned char>(c));
  };
  std::size_t b = 0;
  while (b < wire.size() && std::isspace(static_cast<unsigned char>(wire[b]))) ++b;
  if (b < wire.size() && wire[b] == '"') {
    Value v{{}, true};
    std::size_t i = b;
    bool ok = true;
    while (i < wire.size()) {
      if (isSep(wire[i])) { ++i; continue; }
      if (wire[i] != '"') { ok = false; break; }
      std::string s;
      ++i;
      bool closed = false;
      for (; i < wire.size(); ++i) {
        // Only \" and \\ are escapes; any other backslash is a character.
        if (wire[i] == '\\' && i + 1 < wire.size() && (wire[i + 1] == '"' || wire[i + 1] == '\\')) {
          s += wire[++i];
          continue;
        }
        if (wire[i] == '"') { closed = true; ++i; break; }
        s += wire[i];
      }
      if (!closed) { ok = false; break; }
      v.atoms.push_back({std::move(s), true});
    }
    if (ok) return v;
  }
  Value bare;
  std::size_t i = 0;
  while (i < wire.size()) {
    if (isSep(wire[i])) { ++i; continue; }
    std::size_t e = i;
    while (e < wire.size() && !isSep(wire[e])) ++e;
    const auto token = wire.substr(i, e - i);
    if (!isBareToken(token)) return Value{{{std::string(wire), true}}, false};
    bare.atoms.push_back({std::string(token), false});
    i = e;
  }
  if (bare.atoms.empty()) return Value{{{std::string(wire), true}}, false};
  return bare;
}

inline bool hasQuoted(const Value &v) {
  for (const auto &a : v.atoms)
    if (a.quoted) return true;
  return false;
}

/// XML attribute text.
inline std::string toWire(const Value &v) {
  std::string out;
  if (hasQuoted(v)) {
    if (!v.list && v.atoms.size() == 1) return v.atoms[0].text;
    for (const auto &a : v.atoms) {
      if (!out.empty()) out += ' ';
      out += quote(a.text);
    }
    return out;
  }
  for (const auto &a : v.atoms) {
    if (!out.empty()) out += ' ';
    out += a.text == "TRUE" ? "true" : a.text == "FALSE" ? "false" : a.text;
  }
  return out;
}

/// ClassicVRML value text. A list keeps its brackets so it reads back as one.
inline std::string toClassic(const Value &v) {
  std::string body;
  for (const auto &a : v.atoms) {
    if (!body.empty()) body += ' ';
    if (a.quoted)
      body += quote(a.text);
    else
      body += a.text == "true" ? "TRUE" : a.text == "false" ? "FALSE" : a.text;
  }
  if (v.list) return body.empty() ? "[ ]" : "[ " + body + " ]";
  return body.empty() ? "\"\"" : body;
}

/// JSON text, with `quoteString` producing a JSON string literal.
template <typename Quote> std::string toJson(const Value &v, Quote &&quoteString) {
  const auto atom = [&](const Atom &a) -> std::string {
    if (a.quoted) return quoteString(a.text);
    if (a.text == "true" || a.text == "TRUE") return "true";
    if (a.text == "false" || a.text == "FALSE") return "false";
    if (isJsonNumber(a.text)) return a.text;
    // Normalize X3D-only lexemes (+1, .5, 0x1F) to a JSON number.
    char *end = nullptr;
    const bool hex = a.text.size() > 2 && a.text[0] == '0' && (a.text[1] == 'x' || a.text[1] == 'X');
    const double d = hex ? static_cast<double>(std::strtoul(a.text.c_str(), &end, 16))
                         : std::strtod(a.text.c_str(), &end);
    char buf[32];
    const auto written = std::to_chars(buf, buf + sizeof buf, d); // shortest: .1 is 0.1
    const std::string text(buf, written.ptr);
    return isJsonNumber(text) ? text : quoteString(a.text);
  };
  if (!v.list && v.atoms.size() == 1) return atom(v.atoms[0]);
  std::string out = "[";
  for (std::size_t i = 0; i < v.atoms.size(); ++i) {
    if (i) out += ", ";
    out += atom(v.atoms[i]);
  }
  return out + "]";
}

} // namespace x3d::codec::opaque

#endif // X3D_CODECS_OPAQUE_VALUE_HPP
