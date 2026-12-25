// VrmlTokenizer.hpp
// Shared lexer for the ClassicVRML (.x3dv) and VRML97 (.wrl) text grammars
// (ISO/IEC 19776-2 / ISO/IEC 14772). Both grammars share the same lexical
// structure, so one tokenizer feeds both readers; they differ only in the
// statement grammar layered above.
//
// Lexical rules:
//   * Whitespace and commas are delimiters (comma == whitespace in VRML).
//   * `#` starts a comment that runs to end-of-line. The very first line of a
//     file is the encoding header (`#X3D ...` / `#VRML ...`); the caller peels
//     that off before tokenizing the body, but a `firstLineIsHeader` flag is
//     offered for convenience.
//   * `{ } [ ]` are single-character punctuation tokens.
//   * A double-quoted string is one token; `\"` and `\\` escapes are unescaped
//     into the token text (matching FieldValueIO::parseMFString). The token's
//     `isString` flag records that it was quoted so a bare `USE`-like word is
//     never confused with the literal string "USE".
//   * Everything else is a bare token (identifier or number), delimited by
//     whitespace/comma/punctuation/quote/comment.
//
// Tokens are views into the source text, so lexing allocates only for a string
// that holds an escape. The source must outlive the tokenizer, and the
// tokenizer its tokens.
//
// Header-only, namespace x3d::codec. Depends only on the standard library.
#ifndef X3D_PARSE_VRML_TOKENIZER_HPP
#define X3D_PARSE_VRML_TOKENIZER_HPP

#include "RecursionLimits.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <forward_list>
#include <stdexcept>
#include <string>
#include <string_view>

namespace x3d::codec {

/// Whitespace between VRML tokens; a comma counts as whitespace.
constexpr bool isVrmlSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',';
}

/// A character that ends a bare VRML token.
constexpr bool isVrmlDelimiter(char c) {
  constexpr auto table = [] {
    std::array<bool, 256> t{};
    for (const char d : {' ', '\t', '\r', '\n', ',', '{', '}', '[', ']', '"', '#'})
      t[static_cast<unsigned char>(d)] = true;
    return t;
  }();
  return table[static_cast<unsigned char>(c)];
}

/// One lexical token. `text` is the unescaped contents (for strings) or the raw
/// lexeme (for identifiers/numbers/punctuation). `isString` distinguishes a
/// quoted string from a bare word; `line`/`col` are 1-based for diagnostics.
struct VrmlToken {
  enum class Kind { Identifier, Number, String, Punct, End };
  Kind kind = Kind::End;
  std::string_view text;
  bool isString = false; // true only for Kind::String
  std::size_t line = 0;
  std::size_t col = 0;
  // The last x3d-cpp metadata comment preceding this token (one with a prefix
  // of VrmlTokenizer). Ordinary comments stay trivia. Only the parsers of
  // PROTO, EXTERNPROTO, interface and META statements consume it.
  std::string_view annotation{};
  std::size_t sourceOffset = 0;

  bool isPunct(char c) const {
    return kind == Kind::Punct && text.size() == 1 && text[0] == c;
  }
  bool isWord(std::string_view w) const {
    return !isString && kind != Kind::String && kind != Kind::Punct &&
           kind != Kind::End && text == w;
  }
  bool atEnd() const { return kind == Kind::End; }

  /// The payload of the metadata comment when it is of the `prefix` kind,
  /// otherwise empty.
  std::string_view annotationAfter(std::string_view prefix) const {
    return annotation.starts_with(prefix) ? annotation.substr(prefix.size())
                                          : std::string_view{};
  }
};

/// Streaming tokenizer with one-token lookahead (peek). Constructed over the
/// full body text (header line excluded, or with firstLineIsHeader=true to skip
/// the first physical line automatically).
class VrmlTokenizer {
public:
  static constexpr std::string_view prototypeMetadataPrefix =
      "# x3d-cpp:proto-metadata-v1 ";
  static constexpr std::string_view metaAttributesPrefix =
      "# x3d-cpp:meta-attributes-v1 ";
  /// Fourth word of a header line that parseSceneText put before a fragment. Lines
  /// are then counted from the one after it.
  static constexpr std::string_view fragmentHeader = "x3d-cpp:fragment";
  explicit VrmlTokenizer(std::string_view src, bool firstLineIsHeader = false, std::size_t firstLine = 1)
      : src_(src), line_(firstLine) {
    if (firstLineIsHeader)
      skipFirstLine();
    advance(lookahead_);  // prime first lookahead
    advance(lookahead2_); // prime second lookahead
  }
  VrmlTokenizer(const VrmlTokenizer &) = delete;
  VrmlTokenizer &operator=(const VrmlTokenizer &) = delete;

  /// The next token without consuming it.
  const VrmlToken &peek() const { return lookahead_; }

  /// The token after the next one, without consuming anything. Used for the
  /// `Identifier '{'` two-token lookahead that distinguishes a node value
  /// (`Type {`) from a scalar where the grammar is otherwise ambiguous (e.g. an
  /// unknown proto-instance field). Returns the End token at stream end.
  const VrmlToken &peek2() const { return lookahead2_; }

  /// Consume and return the next token.
  VrmlToken next() {
    const VrmlToken cur = lookahead_;
    lookahead_ = lookahead2_;
    advance(lookahead2_);
    return cur;
  }

  /// True once the stream is exhausted.
  bool atEnd() const { return lookahead_.kind == VrmlToken::Kind::End; }

  /// The text being read; VrmlToken::sourceOffset indexes it.
  std::string_view source() const { return src_; }

  /// Resume lexing at `offset`, a token boundary past the start of peek(). For
  /// a caller that has read a value straight from source().
  void skipTo(std::size_t offset) {
    pos_ = lookahead_.sourceOffset;
    line_ = lookahead_.line;
    lineStart_ = pos_ + 1 - lookahead_.col;
    skipCountingLines(offset);
    advance(lookahead_);
    advance(lookahead2_);
  }

private:
  void skipFirstLine() {
    pos_ = std::min(src_.find('\n', pos_), src_.size());
    if (pos_ < src_.size())
      ++pos_; // consume the newline
    ++line_;
    lineStart_ = pos_;
  }

  std::size_t column() const { return pos_ - lineStart_ + 1; }

  // Move to `end`, counting the lines passed.
  void skipCountingLines(std::size_t end) {
    const auto passed = src_.substr(0, end);
    for (auto nl = passed.find('\n', pos_); nl != std::string_view::npos;
         nl = passed.find('\n', nl + 1)) {
      ++line_;
      lineStart_ = nl + 1;
    }
    pos_ = end;
  }

  // Skip whitespace and comments. Returns the last metadata comment.
  std::string_view skipTrivia() {
    std::string_view metadata;
    for (; pos_ < src_.size(); ++pos_) {
      const char c = src_[pos_];
      if (c == '#') {
        const auto end = std::min(src_.find('\n', pos_), src_.size());
        const auto comment = src_.substr(pos_, end - pos_);
        for (const auto prefix : {prototypeMetadataPrefix, metaAttributesPrefix})
          if (comment.starts_with(prefix)) metadata = comment;
        pos_ = end;
        if (pos_ == src_.size())
          break;
      } else if (!isVrmlSpace(c)) {
        break;
      }
      if (src_[pos_] == '\n') {
        ++line_;
        lineStart_ = pos_ + 1;
      }
    }
    return metadata;
  }

  // Lex the next token into `out`. Two buffered tokens (lookahead_/lookahead2_)
  // are kept so callers can `peek()` and `peek2()`; `next()` shifts them.
  void advance(VrmlToken &out) {
    const auto metadata = skipTrivia();
    out = VrmlToken{VrmlToken::Kind::End, {}, false, line_, column(), metadata, 0};
    if (pos_ >= src_.size())
      return;
    const std::size_t begin = pos_;
    out.sourceOffset = begin;
    const char c = src_[begin];

    // Punctuation.
    if (c == '{' || c == '}' || c == '[' || c == ']') {
      out.kind = VrmlToken::Kind::Punct;
      out.text = src_.substr(begin, 1);
      ++pos_;
      return;
    }

    if (c == '"') {
      out.kind = VrmlToken::Kind::String;
      out.isString = true;
      out.text = readString();
      return;
    }

    // Bare token: run until a delimiter.
    while (pos_ < src_.size() && !isVrmlDelimiter(src_[pos_]))
      ++pos_;
    out.text = src_.substr(begin, pos_ - begin);
    out.kind = looksNumeric(out.text) ? VrmlToken::Kind::Number
                                      : VrmlToken::Kind::Identifier;
  }

  // The unescaped contents of the quoted string at pos_, which moves past it.
  std::string_view readString() {
    const std::size_t begin = pos_ + 1; // past the opening quote
    std::size_t end = begin;
    bool escaped = false;
    while (end < src_.size() && src_[end] != '"') {
      const bool escape = isEscape(end);
      escaped = escaped || escape;
      end += escape ? 2 : 1;
    }
    if (end >= src_.size())
      throw ParseError("ClassicVRML: unterminated string opened at line " + std::to_string(line_) +
                           ", column " + std::to_string(column()), static_cast<std::size_t>(line_));
    skipCountingLines(end + 1); // and the closing quote
    if (!escaped)
      return src_.substr(begin, end - begin);
    std::string &text = unescaped_.emplace_front();
    text.reserve(end - begin);
    for (std::size_t i = begin; i < end; ++i) {
      if (isEscape(i))
        ++i;
      text += src_[i];
    }
    return text;
  }

  // ISO 19776-2 defines exactly two escapes: \" and \\. Any other \x keeps its
  // backslash.
  bool isEscape(std::size_t i) const {
    return src_[i] == '\\' && i + 1 < src_.size() &&
           (src_[i + 1] == '"' || src_[i + 1] == '\\');
  }

  static bool looksNumeric(std::string_view t) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    if (t.empty())
      return false;
    if (t[0] == '+' || t[0] == '-' || t[0] == '.')
      return t.size() > 1 && (digit(t[1]) || t[1] == '.');
    return digit(t[0]);
  }

  std::string_view src_;
  std::forward_list<std::string> unescaped_; // text of strings with an escape
  std::size_t pos_ = 0;
  std::size_t line_;
  std::size_t lineStart_ = 0; // offset of the current line's first character
  VrmlToken lookahead_;       // peek()
  VrmlToken lookahead2_;      // peek2()
};

} // namespace x3d::codec

#endif // X3D_PARSE_VRML_TOKENIZER_HPP
