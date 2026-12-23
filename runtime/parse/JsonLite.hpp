// JsonLite.hpp
// A tiny, dependency-free JSON parser/DOM sufficient for the X3D-JSON encoding
// and the X3DRC wire.
//
// Scope: handles objects, arrays, strings (with the standard JSON escapes
// \" \\ \/ \b \f \n \r \t and \uXXXX), numbers (int/float/exponent), the
// literals true/false/null, comments are not supported (JSON has none). It is a
// deliberate sibling to XmlLite: just enough to read back the X3D-JSON the
// JsonWriter in this project emits, plus typical hand-authored .json. It does
// not aim at exhaustive RFC 8259 validation (e.g. `parse` is lenient about
// trailing garbage after the root value, and accepts a leading UTF-8 BOM).
//
// Memory: a parse makes two passes. The first counts each container's
// elements; the second builds the tree into one block sized from those counts,
// owned by the returned Document. A Value is 24 bytes and refers to its
// children and text inside that block, so the DOM costs at most about 13 times
// the input size (a `[0,0,...]` array) and makes one allocation per document.
//
// Numbers keep their lexeme for wire-string conversion. By default the DOM
// owns the lexeme and stores its decoded double. A reader that consumes the
// tree synchronously can borrow lexemes from the input and convert on demand;
// an array of nothing but numbers is then one Value over its source text
// (Value::numberList), however long it is.
//
// Header-only, namespace x3d::json. No external dependencies.
#ifndef X3D_JSON_LITE_HPP
#define X3D_JSON_LITE_HPP

#include "FromChars.hpp"
#include "RecursionLimits.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace x3d::json {

/// JSON value kinds.
enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };

struct Member;
class Document;

/// A read-only run of array elements or object members inside a Document.
template <class T> class View {
public:
  View() = default;
  View(const T *data, std::size_t size) : data_(data), size_(size) {}
  const T *begin() const { return data_; }
  const T *end() const { return data_ + size_; }
  std::size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }
  const T &operator[](std::size_t i) const { return data_[i]; }
  const T &at(std::size_t i) const {
    if (i >= size_)
      throw std::out_of_range("JsonLite: index out of range");
    return data_[i];
  }
  const T &front() const { return data_[0]; }
  const T &back() const { return data_[size_ - 1]; }

private:
  const T *data_ = nullptr;
  std::size_t size_ = 0;
};
namespace detail {
class Parser;
}

/// One JSON value: a view into the Document that holds it. Copying a Value
/// copies the view, not the children; it stays valid while its Document lives.
/// Objects preserve key order (X3D-JSON ordering is not semantically
/// significant, but preserving it keeps reads deterministic).
class Value {
public:
  Type type = Type::Null;
  bool boolean = false;

private:
  bool numberList_ = false;
  std::uint32_t size_ = 0; // text bytes or element count (here to pack to 24)

public:
  union {
    double number = 0.0; // populated by the owning parse functions
    std::size_t objectOffset; // opening brace offset for Object values
    std::size_t listBytes_;   // text length of a number list; see numberList()
  };

  bool isObject() const { return type == Type::Object; }
  bool isArray() const { return type == Type::Array; }
  bool isString() const { return type == Type::String; }
  bool isNumber() const { return type == Type::Number; }
  bool isBool() const { return type == Type::Bool; }
  bool isNull() const { return type == Type::Null; }

  /// The unescaped text of a String; empty for any other type.
  std::string_view str() const {
    return type == Type::String ? text() : std::string_view{};
  }
  /// A Number's original token, e.g. "3" or "1.5e2"; empty for other types.
  std::string_view numberLexeme() const {
    return type == Type::Number ? text() : std::string_view{};
  }
  /// Convert a Number's lexeme to double. Also works on borrowed lexemes.
  inline double numberAsDouble() const;
  /// Whether this is an Array that parseCompleteBorrowed left as text because
  /// every element is a number. array() is empty for it.
  bool isNumberList() const { return type == Type::Array && numberList_; }
  /// A number list's source text between the brackets: valid JSON numbers
  /// separated by commas and whitespace. Empty for any other value.
  std::string_view numberList() const {
    return isNumberList()
               ? std::string_view{static_cast<const char *>(data_), listBytes_}
               : std::string_view{};
  }
  /// How many numbers numberList() holds.
  std::size_t numberCount() const { return isNumberList() ? size_ : 0; }
  /// Call `use` with each lexeme of numberList(), in order.
  template <class Use> void forEachNumber(Use use) const {
    constexpr std::string_view separators = ", \t\n\r";
    const std::string_view text = numberList();
    for (auto at = text.find_first_not_of(separators); at != std::string_view::npos;) {
      const auto end = std::min(text.find_first_of(separators, at), text.size());
      use(text.substr(at, end - at));
      at = text.find_first_not_of(separators, end);
    }
  }
  /// An Array's elements; empty for any other type and for a number list.
  View<Value> array() const {
    if (type != Type::Array || numberList_ || size_ == 0)
      return {};
    return {static_cast<const Value *>(data_), size_};
  }
  /// An Array's element `i`; throws std::out_of_range past the end or when
  /// this is not an Array. Unlike `array().at(i)`, binding the result to a
  /// reference involves no temporary.
  const Value &at(std::size_t i) const { return array().at(i); }
  /// An Object's members in source order; empty for any other type.
  inline View<Member> object() const;

  /// Look up an object member by key; null if absent or not an object.
  inline const Value *member(std::string_view key) const;

  /// An Array value whose `n` elements are at `items`, which must outlive it.
  static Value arrayOf(const Value *items, std::size_t n) {
    Value v;
    v.type = Type::Array;
    v.data_ = items;
    v.size_ = static_cast<std::uint32_t>(n);
    return v;
  }

private:
  friend class detail::Parser;
  std::string_view text() const {
    return {static_cast<const char *>(data_), size_};
  }
  const void *data_ = nullptr; // text, Value[] or Member[] in the Document
};
static_assert(sizeof(Value) == 24);

/// One object member: its key and value.
struct Member {
  std::string_view first;
  Value second;
};

inline View<Member> Value::object() const {
  if (type != Type::Object || size_ == 0)
    return {};
  return {static_cast<const Member *>(data_), size_};
}

inline const Value *Value::member(std::string_view key) const {
  for (const Member &m : object())
    if (m.first == key)
      return &m.second;
  return nullptr;
}

/// A parsed JSON document: owns the storage its Values point into. Use it like
/// a pointer to the root value.
class Document {
public:
  const Value &root() const { return root_; }
  const Value &operator*() const { return root_; }
  const Value *operator->() const { return &root_; }
  const Value *get() const { return &root_; }
  /// Whether this holds a parsed document (a default-constructed one does not).
  explicit operator bool() const { return storage_ != nullptr; }
  /// Bytes held for the tree and its text.
  std::size_t storageBytes() const { return storageBytes_; }

private:
  friend class detail::Parser;
  std::unique_ptr<std::byte[]> storage_;
  std::size_t storageBytes_ = 0;
  Value root_;
};

namespace detail {

// The number grammar is checked before this conversion. Match strtod's
// signed zero and infinity for JSON values outside the range of double.
inline bool decodeNumber(std::string_view lex, double &value) {
  const char *first = lex.data();
  const char *last = first + lex.size();
  const auto [ptr, ec] = codec::fromChars(first, last, value);
  if (ec == std::errc::result_out_of_range) {
    const bool negative = lex.front() == '-';
    // Underflow or overflow follows the decimal order of magnitude: where
    // the first non-zero digit sits relative to the point, plus the
    // exponent (saturated; past double's range either way).
    const auto e = lex.find_first_of("eE");
    const std::size_t mantEnd = e == std::string_view::npos ? lex.size() : e;
    long long intDigits = 0, leadingFractionZeros = 0;
    bool found = false, seenPoint = false;
    for (std::size_t k = negative ? 1 : 0; k < mantEnd; ++k) {
      const char c = lex[k];
      if (c == '.') {
        seenPoint = true;
      } else if (!seenPoint) {
        if (intDigits > 0 || c != '0') ++intDigits;
      } else if (!found && intDigits == 0) {
        if (c == '0') ++leadingFractionZeros;
        else found = true;
      }
    }
    found = found || intDigits > 0;
    const long long order = intDigits > 0 ? intDigits - 1 : -(leadingFractionZeros + 1);
    long long exponent = 0;
    if (e != std::string_view::npos) {
      std::size_t k = e + 1;
      const bool negExp = lex[k] == '-';
      if (lex[k] == '+' || lex[k] == '-') ++k;
      for (; k < lex.size(); ++k)
        exponent = std::min<long long>(exponent * 10 + (lex[k] - '0'), 1'000'000);
      if (negExp) exponent = -exponent;
    }
    const bool tiny = !found || order + exponent < 0;
    value = tiny ? (negative ? -0.0 : 0.0)
                 : (negative ? -std::numeric_limits<double>::infinity()
                             : std::numeric_limits<double>::infinity());
    return true;
  }
  return ec == std::errc{} && ptr == last;
}

enum class TextStorage { Owned, BorrowLexemes };

/// Two-pass JSON parser over a string. Throws std::runtime_error on malformed
/// input, with a line and column (in bytes) for diagnostics.
class Parser {
public:
  explicit Parser(const std::string &text, TextStorage storage = TextStorage::Owned)
      : s_(text), borrowLexemes_(storage == TextStorage::BorrowLexemes) {}

  Document parse() {
    if (s_.size() > std::numeric_limits<std::uint32_t>::max())
      throw std::runtime_error("JSON: input larger than 4 GiB");
    skipBom();
    const std::size_t begin = i_;
    count();
    i_ = begin;
    Document doc;
    allocate(doc);
    skipWs();
    parseValue(doc.root_);
    skipWs();
    return doc;
  }

  Document parseComplete() {
    auto doc = parse();
    if (i_ != s_.size()) fail("trailing content after JSON value");
    return doc;
  }

private:
  const std::string &s_;
  const bool borrowLexemes_;
  std::size_t i_ = 0;
  std::size_t depth_ = 0; // value nesting depth (DoS guard).

  enum class Container : std::uint8_t { Array, Object, NumberList };

  // First pass: elements per container, in opening order.
  std::vector<std::uint32_t> counts_;
  std::vector<Container> kinds_;
  std::size_t textBytes_ = 0; // text the second pass copies into the block
  std::size_t container_ = 0; // next container index in the second pass

  // Second pass: one block, nodes at the front and text at the back.
  std::byte *nodes_ = nullptr;
  char *text_ = nullptr;
  char *textEnd_ = nullptr;

  [[noreturn]] void fail(const std::string &msg) const {
    const auto end = std::min(i_, s_.size());
    std::size_t line = 1, lineStart = 0;
    for (std::size_t i = 0; i < end; ++i)
      if (s_[i] == '\n') { ++line; lineStart = i + 1; }
    throw std::runtime_error("JSON: " + msg + " at line " + std::to_string(line) +
                             ", column " + std::to_string(end - lineStart + 1));
  }

  void skipBom() {
    if (s_.size() >= 3 && static_cast<unsigned char>(s_[0]) == 0xEF &&
        static_cast<unsigned char>(s_[1]) == 0xBB &&
        static_cast<unsigned char>(s_[2]) == 0xBF)
      i_ = 3;
  }

  void skipWs() {
    while (i_ < s_.size()) {
      char c = s_[i_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
        ++i_;
      else
        break;
    }
  }

  char peek() const { return i_ < s_.size() ? s_[i_] : '\0'; }

  // Counts each container's elements (commas + 1 when it holds any token).
  // Only the structure is read here; the second pass checks the grammar and
  // refuses input whose shape disagrees with these counts. Scanning stops at
  // the end of the first top-level value, as the second pass does.
  void count() {
    struct Open {
      std::size_t index;
      bool any;
    };
    std::vector<Open> stack;
    auto noteToken = [&] {
      if (!stack.empty() && !stack.back().any) {
        stack.back().any = true;
        counts_[stack.back().index] = 1;
      }
    };
    bool started = false;
    while (i_ < s_.size()) {
      const char c = s_[i_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++i_;
        continue;
      }
      if (started && stack.empty())
        return; // the root value has ended
      started = true;
      if (c == '[' || c == '{') {
        noteToken();
        if (stack.size() >= kMaxNestingDepth)
          fail("nesting too deep (>" + std::to_string(kMaxNestingDepth) + ")");
        stack.push_back({counts_.size(), false});
        counts_.push_back(0);
        kinds_.push_back(c == '{' ? Container::Object : Container::Array);
        ++i_;
        if (borrowLexemes_ && c == '[') {
          if (const auto n = scanNumberList()) {
            counts_.back() = n;
            kinds_.back() = Container::NumberList;
            stack.pop_back();
          }
        }
      } else if (c == ']' || c == '}') {
        if (stack.empty())
          return;
        stack.pop_back();
        ++i_;
      } else if (c == ',') {
        if (!stack.empty())
          ++counts_[stack.back().index];
        ++i_;
      } else if (c == ':') {
        ++i_;
      } else if (c == '"') {
        noteToken();
        const std::size_t begin = ++i_;
        bool copied = !borrowLexemes_;
        while (i_ < s_.size() && s_[i_] != '"') {
          copied = copied || s_[i_] == '\\';
          i_ += s_[i_] == '\\' ? 2 : 1;
        }
        if (copied || i_ >= s_.size())
          textBytes_ += std::min(i_, s_.size()) - begin;
        ++i_;
      } else {
        noteToken();
        const std::size_t begin = i_;
        while (i_ < s_.size()) {
          const char d = s_[i_];
          if (d == ',' || d == ']' || d == '}' || d == ':' || d == '"' ||
              d == '[' || d == '{' || d == ' ' || d == '\t' || d == '\n' ||
              d == '\r')
            break;
          ++i_;
        }
        if (!borrowLexemes_)
          textBytes_ += i_ - begin;
      }
    }
  }

  // The number of elements when the array just opened at i_ holds nothing but
  // well-formed numbers; i_ is then past its ']'. Otherwise 0, with i_
  // unchanged, and the array is read element by element.
  std::uint32_t scanNumberList() {
    const char *p = s_.data() + i_;
    const char *const end = s_.data() + s_.size();
    const auto skipSpace = [&] {
      while (p != end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    };
    std::uint32_t n = 0;
    for (;;) {
      skipSpace();
      if (numberProblem(p, end)) return 0;
      ++n;
      skipSpace();
      if (p == end) return 0;
      const char c = *p++;
      if (c == ']') break;
      if (c != ',') return 0;
    }
    i_ = static_cast<std::size_t>(p - s_.data());
    return n;
  }

  // Move `p` past one JSON number. Null when it is well formed, else what is
  // wrong with it at `p`.
  static const char *numberProblem(const char *&p, const char *end) {
    const auto digits = [&] {
      const char *const begin = p;
      while (p != end && *p >= '0' && *p <= '9') ++p;
      return p != begin;
    };
    if (p != end && *p == '-') ++p;
    if (p != end && *p == '0') {
      ++p;
      if (p != end && *p >= '0' && *p <= '9') return "leading zero in number";
    } else if (!digits()) {
      return "invalid number";
    }
    if (p != end && *p == '.') {
      ++p;
      if (!digits()) return "missing fractional digits";
    }
    if (p != end && (*p == 'e' || *p == 'E')) {
      ++p;
      if (p != end && (*p == '+' || *p == '-')) ++p;
      if (!digits()) return "missing exponent digits";
    }
    return nullptr;
  }

  // One block: Value/Member arrays (8-byte aligned sizes) then text. Text is
  // unescaped string content and number lexemes, never longer than the source
  // of the strings and numbers that are not borrowed.
  void allocate(Document &doc) {
    static_assert(sizeof(Value) % alignof(Member) == 0 &&
                  sizeof(Member) % alignof(Member) == 0);
    std::size_t nodeBytes = 0;
    for (std::size_t k = 0; k < counts_.size(); ++k)
      if (kinds_[k] != Container::NumberList)
        nodeBytes += std::size_t(counts_[k]) *
                     (kinds_[k] == Container::Object ? sizeof(Member) : sizeof(Value));
    doc.storageBytes_ = nodeBytes + textBytes_ + 1;
    doc.storage_.reset(new std::byte[doc.storageBytes_]);
    nodes_ = doc.storage_.get();
    text_ = reinterpret_cast<char *>(nodes_ + nodeBytes);
    textEnd_ = text_ + textBytes_;
  }

  template <class T> T *takeNodes(std::size_t n) {
    T *first = reinterpret_cast<T *>(nodes_);
    for (std::size_t k = 0; k < n; ++k)
      ::new (static_cast<void *>(first + k)) T{};
    nodes_ += n * sizeof(T);
    return first;
  }

  void putText(char c) {
    if (text_ == textEnd_)
      fail("text exceeds input");
    *text_++ = c;
  }

  // The first pass counted fewer elements than the second pass found: only
  // truncated or malformed input disagrees.
  [[noreturn]] void shapeMismatch() {
    skipWs();
    fail(i_ >= s_.size() ? "unexpected end of input" : "malformed structure");
  }

  std::uint32_t nextContainer(bool object) {
    if (container_ >= counts_.size() || (kinds_[container_] == Container::Object) != object)
      fail("malformed structure");
    return counts_[container_++];
  }

  void parseValue(Value &out) {
    NestingGuard guard(depth_, "JsonLite"); // bound recursive value nesting.
    skipWs();
    if (i_ >= s_.size())
      fail("unexpected end of input");
    char c = s_[i_];
    switch (c) {
    case '{':
      return parseObject(out);
    case '[':
      return parseArray(out);
    case '"':
      return parseString(out);
    case 't':
    case 'f':
      return parseBool(out);
    case 'n':
      return parseNull(out);
    default:
      if (c == '-' || (c >= '0' && c <= '9'))
        return parseNumber(out);
      fail(std::string("unexpected character '") + c + "'");
    }
  }

  void parseObject(Value &out) {
    const std::uint32_t n = nextContainer(true);
    Member *members = takeNodes<Member>(n);
    out.type = Type::Object;
    out.objectOffset = i_;
    out.data_ = members;
    ++i_; // '{'
    skipWs();
    if (peek() == '}') {
      ++i_;
      if (n != 0)
        fail("malformed structure");
      return;
    }
    std::uint32_t k = 0;
    for (;;) {
      skipWs();
      if (peek() != '"')
        fail("expected string key in object");
      if (k == n)
        shapeMismatch();
      Value key;
      parseString(key);
      members[k].first = key.str();
      skipWs();
      if (peek() != ':')
        fail("expected ':' after object key");
      ++i_; // ':'
      parseValue(members[k].second);
      out.size_ = ++k;
      skipWs();
      char d = peek();
      if (d == ',') {
        ++i_;
        continue;
      }
      if (d == '}') {
        ++i_;
        break;
      }
      fail("expected ',' or '}' in object");
    }
    if (k != n)
      fail("malformed structure");
  }

  void parseArray(Value &out) {
    const std::uint32_t n = nextContainer(false);
    if (kinds_[container_ - 1] == Container::NumberList) {
      // The first pass checked every number, so the next ']' closes the list.
      const std::size_t begin = i_ + 1;
      const std::size_t end = s_.find(']', begin);
      out.type = Type::Array;
      out.numberList_ = true;
      out.data_ = s_.data() + begin;
      out.size_ = n;
      out.listBytes_ = end - begin;
      i_ = end + 1;
      return;
    }
    Value *items = takeNodes<Value>(n);
    out.type = Type::Array;
    out.data_ = items;
    ++i_; // '['
    skipWs();
    if (peek() == ']') {
      ++i_;
      if (n != 0)
        fail("malformed structure");
      return;
    }
    std::uint32_t k = 0;
    for (;;) {
      if (k == n)
        shapeMismatch();
      parseValue(items[k]);
      out.size_ = ++k;
      skipWs();
      char d = peek();
      if (d == ',') {
        ++i_;
        continue;
      }
      if (d == ']') {
        ++i_;
        break;
      }
      fail("expected ',' or ']' in array");
    }
    if (k != n)
      fail("malformed structure");
  }

  void parseString(Value &out) {
    out.type = Type::String;
    if (borrowLexemes_) {
      const char *begin = s_.data() + i_ + 1;
      const char *end = s_.data() + s_.size();
      const char *p = begin;
      while (p != end && *p != '"' && *p != '\\') ++p;
      if (p != end && *p == '"') {
        out.data_ = begin;
        out.size_ = static_cast<std::uint32_t>(p - begin);
        i_ = static_cast<std::size_t>(p - s_.data()) + 1;
        return;
      }
    }
    char *const begin = text_;
    out.data_ = begin;
    ++i_; // opening quote
    while (i_ < s_.size()) {
      char c = s_[i_++];
      if (c == '"') {
        out.size_ = static_cast<std::uint32_t>(text_ - begin);
        return;
      }
      if (c == '\\') {
        if (i_ >= s_.size())
          fail("unterminated escape in string");
        char e = s_[i_++];
        switch (e) {
        case '"':
          putText('"');
          break;
        case '\\':
          putText('\\');
          break;
        case '/':
          putText('/');
          break;
        case 'b':
          putText('\b');
          break;
        case 'f':
          putText('\f');
          break;
        case 'n':
          putText('\n');
          break;
        case 'r':
          putText('\r');
          break;
        case 't':
          putText('\t');
          break;
        case 'u': {
          unsigned cp = parseHex4();
          // JSON surrogate-pair decoding (RFC 8259 §8): a high surrogate
          // (0xD800-0xDBFF) must be followed by a low surrogate (0xDC00-0xDFFF)
          // to form a supplementary-plane code point. Be lenient on a paired
          // surrogate (decode correctly) and pass the lone surrogate through
          // unchanged (the 3-byte branch below then emits invalid UTF-8 for
          // it, but the parser does not throw on the common case).
          if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 1 < s_.size() &&
              s_[i_] == '\\' && s_[i_ + 1] == 'u') {
            const auto nextEscape = i_;
            i_ += 2; // consume the literal backslash-u
            unsigned low = parseHex4();
            if (low >= 0xDC00 && low <= 0xDFFF)
              cp = 0x10000u + ((cp - 0xD800u) << 10) + (low - 0xDC00u);
            else
              i_ = nextEscape; // not a pair: decode the next escape normally
          }
          appendUtf8(cp);
          break;
        }
        default:
          fail("invalid escape in string");
        }
      } else {
        putText(c);
      }
    }
    fail("unterminated string");
  }

  unsigned parseHex4() {
    if (i_ + 4 > s_.size())
      fail("truncated \\u escape");
    unsigned cp = 0;
    for (int k = 0; k < 4; ++k) {
      char h = s_[i_++];
      cp <<= 4;
      if (h >= '0' && h <= '9')
        cp |= unsigned(h - '0');
      else if (h >= 'a' && h <= 'f')
        cp |= unsigned(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F')
        cp |= unsigned(h - 'A' + 10);
      else
        fail("invalid hex digit in \\u escape");
    }
    return cp;
  }

  // Each escape's UTF-8 is no longer than the escape itself, so the text
  // region (input-sized) always has room.
  void appendUtf8(unsigned cp) {
    if (cp < 0x80) {
      putText(static_cast<char>(cp));
    } else if (cp < 0x800) {
      putText(static_cast<char>(0xC0 | (cp >> 6)));
      putText(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      putText(static_cast<char>(0xE0 | (cp >> 12)));
      putText(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      putText(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      // 4-byte UTF-8 for supplementary-plane code points (U+10000..U+10FFFF).
      putText(static_cast<char>(0xF0 | (cp >> 18)));
      putText(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      putText(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      putText(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }

  void parseNumber(Value &out) {
    const std::size_t start = i_;
    const char *p = s_.data() + start;
    const char *const problem = numberProblem(p, s_.data() + s_.size());
    i_ = static_cast<std::size_t>(p - s_.data());
    if (problem) fail(problem);
    out.type = Type::Number;
    const auto len = i_ - start;
    out.size_ = static_cast<std::uint32_t>(len);
    if (borrowLexemes_) {
      out.data_ = s_.data() + start;
      return;
    }
    if (std::size_t(textEnd_ - text_) < len)
      fail("text exceeds input");
    std::memcpy(text_, s_.data() + start, len);
    out.data_ = text_;
    text_ += len;
    if (!decodeNumber(out.numberLexeme(), out.number))
      fail("invalid number");
  }

  void parseBool(Value &out) {
    if (s_.compare(i_, 4, "true") == 0) {
      i_ += 4;
      out.type = Type::Bool;
      out.boolean = true;
      return;
    }
    if (s_.compare(i_, 5, "false") == 0) {
      i_ += 5;
      out.type = Type::Bool;
      out.boolean = false;
      return;
    }
    fail("invalid literal");
  }

  void parseNull(Value &out) {
    if (s_.compare(i_, 4, "null") == 0) {
      i_ += 4;
      out.type = Type::Null;
      return;
    }
    fail("invalid literal");
  }
};

} // namespace detail

inline double Value::numberAsDouble() const {
  double value = 0.0;
  if (isNumber()) detail::decodeNumber(numberLexeme(), value);
  return value;
}

/// Parse a JSON value prefix. Returns the document (its root is never absent
/// on success); throws std::runtime_error on malformed input.
inline Document parse(const std::string &text) {
  detail::Parser p(text);
  return p.parse();
}

// Parse exactly one JSON value, rejecting trailing non-whitespace content.
inline Document parseComplete(const std::string &text) {
  detail::Parser p(text);
  return p.parseComplete();
}

/// Parse a complete value with borrowed numbers and unescaped strings, and with
/// arrays of numbers left as text (Value::isNumberList). The source must outlive
/// the document and remain unchanged while it is in use.
inline Document parseCompleteBorrowed(const std::string &text) {
  detail::Parser p(text, detail::TextStorage::BorrowLexemes);
  return p.parseComplete();
}
inline Document parseCompleteBorrowed(const std::string &&) = delete;

} // namespace x3d::json

#endif // X3D_JSON_LITE_HPP
