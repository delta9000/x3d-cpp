// XmlLite.hpp
// A tiny, dependency-free XML parser/DOM sufficient for X3D documents.
//
// Scope: handles elements, attributes (single- or double-quoted), self-closing
// tags, nested children, XML declarations (<?xml ...?>), DOCTYPE (<!DOCTYPE ...>),
// comments (<!-- ... -->), and the five predefined entities (&amp; &lt; &gt;
// &quot; &apos;) plus numeric character references. It deliberately does not aim
// at full XML conformance (no namespaces, no CDATA processing beyond passthrough,
// no DTD validation) — only what is needed to round-trip the X3D-XML encoding
// emitted by the writer in this project, and to read typical hand-authored .x3d.
//
// Namespace x3d::xml. The authoring runtime supplies the UTF-8 check the
// escapers use.
#ifndef X3D_XML_LITE_HPP
#define X3D_XML_LITE_HPP

#include "RecursionLimits.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

namespace x3d::xml {

/// Text that is not well-formed XML but was read anyway.
struct Recovery {
  std::size_t offset = 0; ///< where it is in the source
  std::string message;
  bool preserved = true;  ///< nothing the author wrote was dropped
};

/// One XML element: tag name, ordered attributes, and child elements. Text
/// content is captured but X3D uses element/attribute structure, not mixed text.
struct Element {
  std::string name;
  // Attributes kept in source order (X3D attribute order is not semantically
  // significant, but preserving it keeps round-tripped output stable/readable).
  std::vector<std::pair<std::string, std::string>> attributes;
  std::vector<std::unique_ptr<Element>> children;
  std::string text; // concatenated character data directly inside this element
  std::size_t sourceOffset = 0; // opening tag offset for parsed elements

  /// Look up an attribute by name, returning null if absent.
  const std::string *attr(std::string_view key) const {
    for (const auto &a : attributes) {
      if (a.first == key) {
        return &a.second;
      }
    }
    return nullptr;
  }

  std::string attrOr(std::string_view key, const std::string &fallback) const {
    const std::string *v = attr(key);
    return v ? *v : fallback;
  }

  bool hasAttr(std::string_view key) const { return attr(key) != nullptr; }

  void setAttr(const std::string &key, std::string value) {
    attributes.emplace_back(key, std::move(value));
  }

  Element *addChild(const std::string &childName) {
    auto child = std::make_unique<Element>();
    child->name = childName;
    Element *raw = child.get();
    children.push_back(std::move(child));
    return raw;
  }
};

/// U+FFFD, written in place of the C0 controls XML 1.0 cannot carry (§2.2
/// Char excludes them even as character references). ClassicVRML strings and
/// API-set values can hold them.
inline constexpr const char *kXmlReplacementChar = "\xEF\xBF\xBD";

/// Whether `c` is a C0 control other than tab, LF and CR.
inline bool isXmlIllegalControl(char c) {
  const auto u = static_cast<unsigned char>(c);
  return u < 0x20 && u != '\t' && u != '\n' && u != '\r';
}

/// True when `name` matches the XML 1.0 Name production (§2.3). Non-ASCII
/// UTF-8 sequences are accepted as name characters; ASCII is checked exactly.
inline bool isName(std::string_view name) {
  if (name.empty()) return false;
  const auto start = [](unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' || c >= 0x80;
  };
  if (!start(static_cast<unsigned char>(name[0]))) return false;
  for (const char ch : name.substr(1)) {
    const auto c = static_cast<unsigned char>(ch);
    if (!start(c) && !(c >= '0' && c <= '9') && c != '-' && c != '.') return false;
  }
  return true;
}

/// Escape a string for use as an XML attribute value. Tab, LF and CR become
/// character references because attribute-value normalization (XML 1.0
/// §3.3.3) turns the literal characters into spaces on reparse. Other C0
/// controls, and each malformed UTF-8 byte, become U+FFFD.
inline std::string escape(const std::string &text) {
  const bool malformed = codec::utf8::firstInvalid(text) != std::string::npos;
  const std::string cleaned = malformed ? codec::utf8::sanitize(text) : std::string();
  const std::string &s = malformed ? cleaned : text;
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    switch (c) {
    case '&': out += "&amp;"; break;
    case '<': out += "&lt;"; break;
    case '>': out += "&gt;"; break;
    case '"': out += "&quot;"; break;
    case '\'': out += "&apos;"; break;
    case '\t': out += "&#x9;"; break;
    case '\n': out += "&#xA;"; break;
    case '\r': out += "&#xD;"; break;
    default:
      if (isXmlIllegalControl(c)) out += kXmlReplacementChar;
      else out += c;
      break;
    }
  }
  return out;
}

/// Make text safe for a CDATA body: a literal `]]>` would close the section
/// early (silently truncating e.g. Script source), so split
/// it across two sections: `]]` ends one, `>` starts the next. The reader
/// concatenates consecutive CDATA sections, restoring the original text. C0
/// controls other than tab, LF and CR, and malformed UTF-8 bytes, become
/// U+FFFD, as in escape(). A CR goes between two sections as a reference, since
/// a reader turns a literal one into LF (XML 1.0 2.11).
inline std::string cdataEscape(const std::string &raw) {
  const bool malformed = codec::utf8::firstInvalid(raw) != std::string::npos;
  const std::string valid = malformed ? codec::utf8::sanitize(raw) : std::string();
  const std::string &text = malformed ? valid : raw;
  std::string cleaned;
  const bool dirty = std::any_of(text.begin(), text.end(), isXmlIllegalControl);
  if (dirty) {
    cleaned.reserve(text.size());
    for (char c : text) {
      if (isXmlIllegalControl(c)) cleaned += kXmlReplacementChar;
      else cleaned += c;
    }
  }
  const std::string &s = dirty ? cleaned : text;
  std::string out;
  out.reserve(s.size());
  std::size_t i = 0;
  while (i < s.size()) {
    const std::size_t hit = s.find_first_of("]\r", i);
    if (hit == std::string::npos) {
      out.append(s, i, std::string::npos);
      break;
    }
    out.append(s, i, hit - i);
    if (s[hit] == '\r') {
      out += "]]>&#xD;<![CDATA[";
      i = hit + 1;
    } else if (s.compare(hit, 3, "]]>") == 0) {
      out += "]]]]><![CDATA[>";
      i = hit + 3;
    } else {
      out += ']';
      i = hit + 1;
    }
  }
  return out;
}

/// Decode the predefined entities and numeric character references in `s`.
inline std::string unescape(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size();) {
    if (s[i] != '&') {
      out += s[i++];
      continue;
    }
    // A reference ends at the first ';'. Stopping at the next '&' keeps the
    // scan linear: searching the rest of the string for every '&' made a few
    // megabytes of '&' take minutes.
    std::size_t semi = i + 1;
    while (semi < s.size() && s[semi] != ';' && s[semi] != '&')
      ++semi;
    if (semi == s.size() || s[semi] != ';') {
      out += s[i++];
      continue;
    }
    const auto ent = s.substr(i + 1, semi - i - 1);
    if (ent == "amp") {
      out += '&';
    } else if (ent == "lt") {
      out += '<';
    } else if (ent == "gt") {
      out += '>';
    } else if (ent == "quot") {
      out += '"';
    } else if (ent == "apos") {
      out += '\'';
    } else if (!ent.empty() && ent[0] == '#') {
      // XML CharRef grammar permits only decimal digits or lowercase-x hex.
      const bool hex = ent.size() > 1 && ent[1] == 'x';
      const std::size_t start = hex ? 2 : 1;
      const std::uint32_t base = hex ? 16 : 10;
      std::uint32_t cp = 0;
      if (start == ent.size())
        throw std::runtime_error("XML: empty character reference '&" + std::string(ent) + ";'");
      for (std::size_t j = start; j < ent.size(); ++j) {
        const char c = ent[j];
        const std::uint32_t digit = c >= '0' && c <= '9' ? c - '0'
            : c >= 'a' && c <= 'f' ? c - 'a' + 10
            : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16;
        if (digit >= base || cp > (0x10FFFFu - digit) / base)
          throw std::runtime_error("XML: invalid character reference '&" + std::string(ent.substr(0, 16)) + ";'");
        cp = cp * base + digit;
      }
      // XML 1.0 Char production excludes controls, surrogates and FFFE/FFFF.
      if (!(cp == 9 || cp == 10 || cp == 13 ||
            (cp >= 0x20 && cp <= 0xD7FF) ||
            (cp >= 0xE000 && cp <= 0xFFFD) ||
            (cp >= 0x10000 && cp <= 0x10FFFF)))
        throw std::runtime_error("XML: character reference '&" + std::string(ent.substr(0, 16)) +
                                 ";' names a code point XML does not allow");
      if (cp < 0x80) {
        out += static_cast<char>(cp);
      } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      }
    } else {
      // Unknown entity: pass through verbatim (keeps it lossless-ish).
      out += '&';
      out += ent;
      out += ';';
      i = semi + 1;
      continue;
    }
    i = semi + 1;
  }
  return out;
}

/// A minimal recursive-descent XML parser producing an Element tree.
class Parser {
public:
  explicit Parser(std::string source) : owned_(std::move(source)), src_(owned_) {}
  /// Parse `source` in place; it must outlive the parser.
  static Parser borrowing(std::string_view source) { return Parser(source, Borrow{}); }
  Parser(const Parser &) = delete; // src_ may view owned_
  Parser &operator=(const Parser &) = delete;

  /// Parse and return the single root element. Throws std::runtime_error on a
  /// structural error (unbalanced tags, EOF inside a tag, etc.); its message
  /// ends with the 1-based line and column where parsing stopped.
  /// Recoveries that did not stop the parse are appended to `recovered`.
  std::unique_ptr<Element> parse(std::vector<Recovery> *recovered = nullptr) {
    recovered_ = recovered;
    try {
      skipProlog();
      if (pos_ >= src_.size() || src_[pos_] != '<') {
        throw std::runtime_error("XML: expected root element");
      }
      return parseElement();
    } catch (const std::runtime_error &e) {
      // Typed errors (resource limits, cancellation) keep their type for callers that rethrow them.
      if (typeid(e) != typeid(std::runtime_error)) throw;
      throw ParseError(std::string(e.what()) + where(pos_), lineAt(std::min(pos_, src_.size())));
    }
  }

private:
  /// " at line L, column C" for a source position (columns count bytes).
  std::string where(std::size_t pos) const {
    const std::size_t end = std::min(pos, src_.size());
    std::size_t lineStart = 0;
    for (std::size_t i = 0; i < end; ++i)
      if (src_[i] == '\n') lineStart = i + 1;
    return " at line " + std::to_string(lineAt(end)) + ", column " +
           std::to_string(end - lineStart + 1);
  }
  std::size_t lineAt(std::size_t offset) const {
    return 1 + static_cast<std::size_t>(std::count(
                   src_.begin(), src_.begin() + static_cast<std::ptrdiff_t>(offset), '\n'));
  }

  struct Borrow {};
  Parser(std::string_view source, Borrow) : src_(source) {}

  std::string owned_;
  std::string_view src_;
  std::size_t pos_ = 0;
  std::size_t depth_ = 0; // element nesting depth (DoS guard).
  std::vector<Recovery> *recovered_ = nullptr;

  // A hostile document gets few notes.
  static constexpr std::size_t kMaxRecoveries = 100;

  void noteRecovery(std::size_t offset, std::string message, bool preserved) {
    if (recovered_ && recovered_->size() < kMaxRecoveries)
      recovered_->push_back({offset, std::move(message), preserved});
  }

  /// Report the first attribute name an element repeats.
  void checkRepeatedAttributes(const Element &el) {
    if (!recovered_ || el.attributes.size() < 2) return;
    std::vector<std::string_view> names;
    names.reserve(el.attributes.size());
    for (const auto &attribute : el.attributes) names.push_back(attribute.first);
    std::sort(names.begin(), names.end());
    const auto repeated = std::adjacent_find(names.begin(), names.end());
    if (repeated != names.end())
      noteRecovery(el.sourceOffset, "<" + el.name + "> repeats attribute '" + std::string(*repeated) +
                                        "'; only one value is used", false);
  }

  static bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  }

  void skipSpace() {
    while (pos_ < src_.size() && isSpace(src_[pos_])) {
      ++pos_;
    }
  }

  /// Skip the XML declaration, DOCTYPE, comments, and whitespace before root.
  void skipProlog() {
    for (;;) {
      skipSpace();
      if (pos_ + 1 >= src_.size() || src_[pos_] != '<') {
        return;
      }
      if (src_.compare(pos_, 4, "<!--") == 0) {
        skipComment();
      } else if (src_[pos_ + 1] == '?') {
        std::size_t end = src_.find("?>", pos_);
        if (end == std::string::npos) {
          throw std::runtime_error("XML: unterminated <? ?>");
        }
        pos_ = end + 2;
      } else if (src_[pos_ + 1] == '!') {
        // DOCTYPE or other declaration. A DOCTYPE may carry an internal subset
        // (<!DOCTYPE name [ ... ]>) whose entity/element decls contain their own
        // '>' chars, so skip past the matching ']' before seeking the closing
        // '>' — otherwise we stop inside the subset and miss the root element.
        std::size_t end = src_.find('>', pos_);
        std::size_t bracket = src_.find('[', pos_);
        if (end != std::string::npos && bracket != std::string::npos &&
            bracket < end) {
          std::size_t close = src_.find(']', bracket);
          if (close == std::string::npos) {
            throw std::runtime_error(
                "XML: unterminated DOCTYPE internal subset");
          }
          end = src_.find('>', close);
        }
        if (end == std::string::npos) {
          throw std::runtime_error("XML: unterminated <! ...>");
        }
        pos_ = end + 1;
      } else {
        return; // start of the root element
      }
    }
  }

  void skipComment() {
    std::size_t end = src_.find("-->", pos_);
    if (end == std::string::npos) {
      throw std::runtime_error("XML: unterminated comment");
    }
    pos_ = end + 3;
  }

  std::string_view parseName() {
    std::size_t start = pos_;
    while (pos_ < src_.size()) {
      char c = src_[pos_];
      if (isSpace(c) || c == '>' || c == '/' || c == '=') {
        break;
      }
      ++pos_;
    }
    const std::string_view name(src_.data() + start, pos_ - start);
    if (!name.empty() && !isName(name))
      throw std::runtime_error("XML: invalid name '" + std::string(name) + "'");
    return name;
  }

  // XML 1.0 2.11 and 3.3.3: normalize literal whitespace before decoding
  // references. Ordinary numeric arrays and tokens need only the final copy.
  static std::string attributeValue(std::string_view value) {
    const auto special = [](char c) {
      return c == '&' || c == '\t' || c == '\r' || c == '\n';
    };
    auto i = std::find_if(value.begin(), value.end(), special);
    if (i == value.end()) return std::string(value);
    std::string raw;
    raw.reserve(value.size());
    raw.append(value.begin(), i);
    bool hasEntity = false;
    for (; i != value.end(); ++i) {
      const char c = *i;
      if (c == '\r' && i + 1 != value.end() && i[1] == '\n') ++i;
      hasEntity |= c == '&';
      raw += isSpace(c) ? ' ' : c;
    }
    if (hasEntity) return unescape(raw);
    return raw;
  }

  // XML 1.0 2.11: a literal CR LF, or a CR on its own, reads as LF.
  static std::string lineEnds(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (text[i] != '\r') out += text[i];
      else if (i + 1 == text.size() || text[i + 1] != '\n') out += '\n';
    }
    return out;
  }
  static void appendText(std::string &to, std::string_view text) {
    if (text.find('\r') == std::string_view::npos) to += text;
    else to += lineEnds(text);
  }

  // A bad character reference is reported where its value starts.
  template <class Decode> std::string decoded(std::size_t start, Decode &&decode) {
    try {
      return decode();
    } catch (const std::runtime_error &) {
      pos_ = start;
      throw;
    }
  }

  std::unique_ptr<Element> parseElement() {
    // Precondition: src_[pos_] == '<' and not a comment/PI/decl.
    NestingGuard guard(depth_, "XML"); // bound parseElement<->parseContent.
    auto el = std::make_unique<Element>();
    el->sourceOffset = pos_++; // consume '<'
    el->name = parseName();
    if (el->name.empty()) {
      throw std::runtime_error("XML: empty element name");
    }

    // Attributes.
    for (;;) {
      skipSpace();
      if (pos_ >= src_.size()) {
        throw std::runtime_error("XML: end of file inside the <" + el->name + "> tag");
      }
      char c = src_[pos_];
      if (c == '/') {
        // Self-closing tag.
        if (pos_ + 1 >= src_.size() || src_[pos_ + 1] != '>') {
          throw std::runtime_error("XML: malformed self-closing tag");
        }
        checkRepeatedAttributes(*el);
        pos_ += 2;
        return el;
      }
      if (c == '>') {
        checkRepeatedAttributes(*el);
        ++pos_;
        break; // proceed to children/content
      }
      // Attribute name="value".
      const auto key = parseName();
      skipSpace();
      if (pos_ >= src_.size() || src_[pos_] != '=') {
        throw std::runtime_error("XML: expected '=' after attribute name '" +
                                 std::string(key) + "'");
      }
      ++pos_; // '='
      skipSpace();
      if (pos_ >= src_.size() || (src_[pos_] != '"' && src_[pos_] != '\'')) {
        throw std::runtime_error("XML: attribute '" + std::string(key) + "' needs a quoted value");
      }
      char quote = src_[pos_++];
      std::size_t vstart = pos_;
      pos_ = src_.find(quote, pos_);
      if (pos_ == std::string::npos) {
        pos_ = vstart - 1; // report the opening quote
        throw std::runtime_error("XML: unterminated value of attribute '" + std::string(key) + "'");
      }
      // Lenient recovery for an inner same-kind quote inside the value (e.g.
      // single-quoted content that itself contains an apostrophe:
      // content='it's here'). In well-formed XML the char immediately after the
      // closing quote is whitespace, '>', '/', or EOF. If instead it is some
      // other character, this quote almost certainly closed the value too early
      // and the *real* close is a later same-kind quote. Widen the value to the
      // first later same-kind quote that is itself followed by a well-formed
      // close and lies before the start tag's '>', note it, and continue. Taking
      // the first such quote, not the last, keeps a following attribute
      // (content='it's' title='x') out of the value. This shape cannot occur in
      // valid XML, so well-formed documents always take the unchanged path.
      {
        auto closesWell = [&](std::size_t q) {
          const std::size_t after = q + 1;
          return after >= src_.size() || isSpace(src_[after]) || src_[after] == '>' ||
                 src_[after] == '/';
        };
        if (!closesWell(pos_)) {
          // Find the start-tag close '>' that bounds this attribute list.
          const std::size_t tagEnd = src_.find('>', pos_);
          std::size_t close = std::string::npos;
          for (std::size_t scan = pos_ + 1;
               scan < src_.size() && (tagEnd == std::string::npos || scan < tagEnd); ++scan)
            if (src_[scan] == quote && closesWell(scan)) {
              close = scan;
              break;
            }
          if (close != std::string::npos) {
            noteRecovery(vstart - 1,
                         "the value of attribute '" + std::string(key) + "' of <" + el->name +
                             "> holds an unescaped " +
                             (quote == '\'' ? "apostrophe" : "double quote") +
                             "; it was read up to the next quote that closes it", true);
            pos_ = close;
          }
          // else: no later same-kind quote closes it before tag end: accept
          // the original (narrow) value, matching prior behavior.
        }
      }
      const std::string_view value(src_.data() + vstart, pos_ - vstart);
      ++pos_; // closing quote
      el->attributes.emplace_back(key, decoded(vstart, [&] { return attributeValue(value); }));
    }

    // Content: children + text until the matching end tag.
    parseContent(*el);
    return el;
  }

  void parseContent(Element &parent) {
    for (;;) {
      if (pos_ >= src_.size()) {
        pos_ = parent.sourceOffset; // report the element left open
        throw std::runtime_error("XML: end of file before </" + parent.name + ">, which closes the element opened");
      }
      if (src_[pos_] == '<') {
        if (src_.compare(pos_, 4, "<!--") == 0) {
          skipComment();
          continue;
        }
        if (src_.compare(pos_, 9, "<![CDATA[") == 0) {
          std::size_t end = src_.find("]]>", pos_);
          if (end == std::string::npos) {
            throw std::runtime_error("XML: unterminated CDATA");
          }
          appendText(parent.text, src_.substr(pos_ + 9, end - (pos_ + 9)));
          pos_ = end + 3;
          continue;
        }
        if (pos_ + 1 < src_.size() && src_[pos_ + 1] == '/') {
          // End tag.
          const std::size_t tag = pos_;
          pos_ += 2;
          const auto close = parseName();
          skipSpace();
          if (pos_ >= src_.size() || src_[pos_] != '>') {
            throw std::runtime_error("XML: malformed end tag </" + std::string(close) + ">");
          }
          ++pos_;
          if (close != parent.name) {
            pos_ = tag;
            throw std::runtime_error("XML: end tag </" + std::string(close) +
                                     "> does not match <" + parent.name + "> opened at line " +
                                     std::to_string(lineAt(parent.sourceOffset)) + ",");
          }
          return;
        }
        if (pos_ + 1 < src_.size() && src_[pos_ + 1] == '?') {
          std::size_t end = src_.find("?>", pos_);
          if (end == std::string::npos) {
            throw std::runtime_error("XML: unterminated <? ?>");
          }
          pos_ = end + 2;
          continue;
        }
        // Child element.
        parent.children.push_back(parseElement());
      } else {
        // Text run.
        std::size_t start = pos_;
        while (pos_ < src_.size() && src_[pos_] != '<') {
          ++pos_;
        }
        const std::string_view chunk(src_.data() + start, pos_ - start);
        // Only keep non-whitespace text (X3D text content is rare).
        bool allSpace = true;
        for (char c : chunk) {
          if (!isSpace(c)) {
            allSpace = false;
            break;
          }
        }
        if (!allSpace) {
          if (chunk.find('&') == std::string_view::npos)
            appendText(parent.text, chunk);
          else
            parent.text += decoded(start, [&] { return unescape(lineEnds(chunk)); });
        }
      }
    }
  }
};

/// Convenience: parse a full XML document string into its root element.
inline std::unique_ptr<Element> parse(const std::string &source,
                                      std::vector<Recovery> *recovered = nullptr) {
  return Parser::borrowing(source).parse(recovered);
}

} // namespace x3d::xml

#endif // X3D_XML_LITE_HPP
