#include "FieldValueIO.hpp"
#include "CoreTypes.hpp"
#include "FieldValue.hpp"
#include "FromChars.hpp"
#include "ResourceBudget.hpp"
#include "WriterOptions.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace x3d::runtime {

namespace {
// MF tuple values are viewed as flat scalar arrays (FieldValue::floats and
// doubles), which needs the tuple types to be tightly packed scalars.
#define X3D_FIELD_VALUE_PACKED(T, S, N)                                                  \
  static_assert(sizeof(x3d::core::T) == sizeof(S) * (N) &&                               \
                    alignof(x3d::core::T) == alignof(S) &&                               \
                    std::is_standard_layout_v<x3d::core::T> &&                           \
                    std::is_trivially_copyable_v<x3d::core::T>,                          \
                #T " must be " #N " packed " #S "s");
X3D_FIELD_VALUE_PACKED(SFVec2f, float, 2)
X3D_FIELD_VALUE_PACKED(SFVec3f, float, 3)
X3D_FIELD_VALUE_PACKED(SFVec4f, float, 4)
X3D_FIELD_VALUE_PACKED(SFColor, float, 3)
X3D_FIELD_VALUE_PACKED(SFColorRGBA, float, 4)
X3D_FIELD_VALUE_PACKED(SFRotation, float, 4)
X3D_FIELD_VALUE_PACKED(SFMatrix3f, float, 9)
X3D_FIELD_VALUE_PACKED(SFMatrix4f, float, 16)
X3D_FIELD_VALUE_PACKED(SFVec2d, double, 2)
X3D_FIELD_VALUE_PACKED(SFVec3d, double, 3)
X3D_FIELD_VALUE_PACKED(SFVec4d, double, 4)
X3D_FIELD_VALUE_PACKED(SFQuaternion, double, 4)
X3D_FIELD_VALUE_PACKED(SFMatrix3d, double, 9)
X3D_FIELD_VALUE_PACKED(SFMatrix4d, double, 16)
#undef X3D_FIELD_VALUE_PACKED

template <class T> constexpr std::size_t scalars = 0;
#define X3D_FV_SCALARS(T, N) template <> constexpr std::size_t scalars<core::T> = N;
X3D_FV_SCALARS(SFVec2f, 2) X3D_FV_SCALARS(SFVec3f, 3) X3D_FV_SCALARS(SFVec4f, 4)
X3D_FV_SCALARS(SFColor, 3) X3D_FV_SCALARS(SFColorRGBA, 4) X3D_FV_SCALARS(SFRotation, 4)
X3D_FV_SCALARS(SFMatrix3f, 9) X3D_FV_SCALARS(SFMatrix4f, 16)
X3D_FV_SCALARS(SFVec2d, 2) X3D_FV_SCALARS(SFVec3d, 3) X3D_FV_SCALARS(SFVec4d, 4)
X3D_FV_SCALARS(SFQuaternion, 4) X3D_FV_SCALARS(SFMatrix3d, 9) X3D_FV_SCALARS(SFMatrix4d, 16)
#undef X3D_FV_SCALARS
template <> constexpr std::size_t scalars<float> = 1;
template <> constexpr std::size_t scalars<double> = 1;

template <class S> struct ScalarOf { using type = void; };
#define X3D_FV_SCALAR_OF(T, S) template <> struct ScalarOf<core::T> { using type = S; };
X3D_FV_SCALAR_OF(SFVec2f, float) X3D_FV_SCALAR_OF(SFVec3f, float) X3D_FV_SCALAR_OF(SFVec4f, float)
X3D_FV_SCALAR_OF(SFColor, float) X3D_FV_SCALAR_OF(SFColorRGBA, float)
X3D_FV_SCALAR_OF(SFRotation, float) X3D_FV_SCALAR_OF(SFMatrix3f, float)
X3D_FV_SCALAR_OF(SFMatrix4f, float) X3D_FV_SCALAR_OF(SFVec2d, double)
X3D_FV_SCALAR_OF(SFVec3d, double) X3D_FV_SCALAR_OF(SFVec4d, double)
X3D_FV_SCALAR_OF(SFQuaternion, double) X3D_FV_SCALAR_OF(SFMatrix3d, double)
X3D_FV_SCALAR_OF(SFMatrix4d, double)
#undef X3D_FV_SCALAR_OF
template <> struct ScalarOf<float> { using type = float; };
template <> struct ScalarOf<double> { using type = double; };

template <class S, class V> std::span<const S> flat(const V &v) {
  using T = std::decay_t<V>;
  if constexpr (std::is_same_v<typename ScalarOf<T>::type, S>) {
    return {reinterpret_cast<const S *>(&v), scalars<T>};
  } else if constexpr (requires { typename T::value_type; } && !std::is_same_v<T, std::string> &&
                       !std::is_same_v<T, std::vector<bool>>) {
    using E = typename T::value_type;
    if constexpr (std::is_same_v<typename ScalarOf<E>::type, S>)
      return {reinterpret_cast<const S *>(v.data()), v.size() * scalars<E>};
    else
      return {};
  } else {
    return {};
  }
}

std::vector<std::string> splitTokens(const std::string &s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',') {
      if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) out.push_back(std::move(cur));
  return out;
}
} // namespace

FieldValue::FieldValue(core::X3DFieldType type) : type_(type) {
  using T = core::X3DFieldType;
  auto identity3 = [](auto m) { for (int i = 0; i < 3; ++i) m.matrix[i][i] = 1; return m; };
  auto identity4 = [](auto m) { for (int i = 0; i < 4; ++i) m.matrix[i][i] = 1; return m; };
  switch (type) {
  case T::SFBool: storage_ = false; break;
  case T::SFInt32: storage_ = 0; break;
  case T::SFFloat: storage_ = 0.0f; break;
  case T::SFDouble: storage_ = 0.0; break;
  case T::SFTime: storage_ = -1.0; break;
  case T::SFString: case T::SFEnum: storage_ = std::string(); break;
  case T::SFVec2f: storage_ = SFVec2f{}; break;
  case T::SFVec3f: storage_ = SFVec3f{}; break;
  case T::SFVec4f: storage_ = SFVec4f{0, 0, 0, 1}; break;
  case T::SFVec2d: storage_ = SFVec2d{}; break;
  case T::SFVec3d: storage_ = SFVec3d{}; break;
  case T::SFVec4d: storage_ = SFVec4d{0, 0, 0, 1}; break;
  case T::SFColor: storage_ = SFColor{}; break;
  case T::SFColorRGBA: storage_ = SFColorRGBA{}; break;
  case T::SFRotation: storage_ = SFRotation{0, 0, 1, 0}; break;
  case T::SFQuaternion: storage_ = SFQuaternion{0, 0, 0, 1}; break;
  case T::SFMatrix3f: storage_ = identity3(SFMatrix3f{}); break;
  case T::SFMatrix4f: storage_ = identity4(SFMatrix4f{}); break;
  case T::SFMatrix3d: storage_ = identity3(SFMatrix3d{}); break;
  case T::SFMatrix4d: storage_ = identity4(SFMatrix4d{}); break;
  case T::SFImage: storage_ = SFImage{0, 0, 0, {}}; break;
  case T::SFNode: storage_ = SFNode{}; break;
  case T::MFBool: storage_ = std::vector<bool>{}; break;
  case T::MFInt32: storage_ = std::vector<int>{}; break;
  case T::MFFloat: storage_ = std::vector<float>{}; break;
  case T::MFDouble: case T::MFTime: storage_ = std::vector<double>{}; break;
  case T::MFString: case T::MFEnum: storage_ = std::vector<std::string>{}; break;
  case T::MFVec2f: storage_ = MFVec2f{}; break;
  case T::MFVec3f: storage_ = MFVec3f{}; break;
  case T::MFVec4f: storage_ = MFVec4f{}; break;
  case T::MFVec2d: storage_ = MFVec2d{}; break;
  case T::MFVec3d: storage_ = MFVec3d{}; break;
  case T::MFVec4d: storage_ = MFVec4d{}; break;
  case T::MFColor: storage_ = MFColor{}; break;
  case T::MFColorRGBA: storage_ = MFColorRGBA{}; break;
  case T::MFRotation: storage_ = MFRotation{}; break;
  case T::MFQuaternion: storage_ = MFQuaternion{}; break;
  case T::MFMatrix3f: storage_ = MFMatrix3f{}; break;
  case T::MFMatrix4f: storage_ = MFMatrix4f{}; break;
  case T::MFMatrix3d: storage_ = MFMatrix3d{}; break;
  case T::MFMatrix4d: storage_ = MFMatrix4d{}; break;
  case T::MFImage: storage_ = MFImage{}; break;
  case T::MFNode: storage_ = MFNode{}; break;
  default: throw std::invalid_argument("FieldValue: unknown field type");
  }
}

bool FieldValue::isMF() const {
  return (type_ >= core::X3DFieldType::MFBool && type_ <= core::X3DFieldType::MFVec4f) ||
         type_ == core::X3DFieldType::MFEnum;
}

bool FieldValue::operator==(const FieldValue &) const = default;

std::span<const float> FieldValue::floats() const {
  return std::visit([](const auto &v) { return flat<float>(v); }, storage_);
}

std::span<const double> FieldValue::doubles() const {
  return std::visit([](const auto &v) { return flat<double>(v); }, storage_);
}

std::any FieldValue::toAny() const {
  if (type_ == core::X3DFieldType::MFEnum) {
    std::string joined;
    for (const auto &t : std::get<std::vector<std::string>>(storage_)) {
      if (!joined.empty()) joined += ' ';
      joined += t;
    }
    return joined;
  }
  return std::visit([](const auto &v) { return std::any(v); }, storage_);
}

std::optional<FieldValue> FieldValue::fromAny(core::X3DFieldType type, const std::any &v) {
  FieldValue out(type);
  if (type == core::X3DFieldType::MFEnum) {
    if (const auto *s = std::any_cast<std::string>(&v)) {
      out.storage_ = splitTokens(*s);
      return out;
    }
  }
  const bool ok = std::visit(
      [&](auto &slot) {
        using T = std::decay_t<decltype(slot)>;
        if (const auto *p = std::any_cast<T>(&v)) {
          slot = *p;
          return true;
        }
        return false;
      },
      out.storage_);
  if (!ok) return std::nullopt;
  return out;
}

std::optional<FieldValue> readFieldValue(const nodes::X3DNode &node,
                                         const core::FieldInfo &field) {
  if (field.isEnum()) {
    if (!field.getEnumString) return std::nullopt;
    return FieldValue::fromAny(field.type, std::any(field.getEnumString(node)));
  }
  if (!field.get) return std::nullopt;
  const std::any v = field.get(node);
  // An initializeOnly or inputOutput author field declared without a value
  // stores nothing and holds its type's default. An outputOnly field that has
  // never been sent has no value.
  if (!v.has_value()) {
    if (field.access == core::AccessType::InputOutput ||
        field.access == core::AccessType::InitializeOnly)
      return FieldValue(field.type);
    return std::nullopt;
  }
  return FieldValue::fromAny(field.type, v);
}

bool sameFieldValue(core::X3DFieldType type, const std::any &a, const std::any &b) {
  if (type == core::X3DFieldType::MFEnum) { // a token string or a list
    const auto fa = FieldValue::fromAny(type, a);
    const auto fb = FieldValue::fromAny(type, b);
    return fa && fb && *fa == *fb;
  }
  constexpr auto sameSpan = [](auto x, auto y) {
    if (x.empty() || x.size() != y.size()) return false;
    for (std::size_t i = 0; i < x.size(); ++i)
      if (!(x[i] == y[i]) && !(x[i] != x[i] && y[i] != y[i])) return false;
    return true;
  };
  // The values are compared in place: they can be large arrays.
  return std::visit(
      [&](const auto &slot) {
        using T = std::decay_t<decltype(slot)>;
        const auto *x = std::any_cast<T>(&a);
        const auto *y = std::any_cast<T>(&b);
        if (!x || !y) return false;
        return *x == *y || sameSpan(flat<float>(*x), flat<float>(*y)) ||
               sameSpan(flat<double>(*x), flat<double>(*y));
      },
      FieldValue(type).storage());
}

} // namespace x3d::runtime

namespace x3d::codec {

std::string stripEnumQuotes(const std::string &wire) {
  if (wire.find('"') == std::string::npos)
    return wire;
  std::string out;
  out.reserve(wire.size());
  for (char c : wire)
    if (c != '"')
      out += c;
  return out;
}

namespace {

// The strings of a list: quoted ones, and bare ones that end at white space.
std::vector<std::string> splitStringList(const std::string &s) {
  std::string buf = s;
  // Strip a single outer pair of brackets, allowing surrounding whitespace.
  std::size_t lo = 0;
  while (lo < buf.size() && (buf[lo] == ' ' || buf[lo] == '\t' ||
                             buf[lo] == '\n' || buf[lo] == '\r'))
    ++lo;
  std::size_t hi = buf.size();
  while (hi > lo && (buf[hi - 1] == ' ' || buf[hi - 1] == '\t' ||
                     buf[hi - 1] == '\n' || buf[hi - 1] == '\r'))
    --hi;
  if (lo < hi && buf[lo] == '[' && buf[hi - 1] == ']') {
    buf = buf.substr(lo + 1, hi - lo - 2);
  }
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < buf.size()) {
    while (i < buf.size() &&
           (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\n' ||
            buf[i] == '\r' || buf[i] == ','))
      ++i;
    if (i >= buf.size())
      break;
    if (buf[i] == '"') {
      ++i;
      std::string cur;
      while (i < buf.size() && buf[i] != '"') {
        if (buf[i] == '\\' && i + 1 < buf.size() &&
            (buf[i + 1] == '"' || buf[i + 1] == '\\')) {
          // ISO 19776 defines exactly two escapes: \" and \\. Any other \x
          // keeps its backslash (c:\new\tex must not
          // become c:newtex).
          cur += buf[i + 1];
          i += 2;
        } else {
          cur += buf[i++];
        }
      }
      if (i < buf.size())
        ++i; // closing quote
      out.push_back(cur);
    } else {
      std::size_t j = i;
      while (j < buf.size() && buf[j] != ' ' && buf[j] != '\t' &&
             buf[j] != '\n' && buf[j] != '\r')
        ++j;
      out.push_back(buf.substr(i, j - i));
      i = j;
    }
  }
  return out;
}

std::string_view trimWhiteSpace(std::string_view text) {
  constexpr std::string_view space = " \t\r\n";
  const std::size_t first = text.find_first_not_of(space);
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(space) - first + 1);
}

// True for text that does not start a list of quoted strings, brackets aside.
// ISO/IEC 19776-1 5.15 has every string of an MFString in double quotes and
// gives no meaning to text without them.
bool isUnquotedMFString(std::string_view text) {
  text = trimWhiteSpace(text);
  if (text.size() > 1 && text.front() == '[' && text.back() == ']')
    text = trimWhiteSpace(text.substr(1, text.size() - 2));
  if (text.empty()) return false;
  const std::size_t first = text.find_first_not_of(" \t\r\n,");
  return first == std::string_view::npos || text[first] != '"';
}

} // namespace

std::string enumInputTokens(const std::string &wire, std::string_view nodeType,
                            std::string_view field) {
  if ((nodeType == "FontStyle" || nodeType == "ScreenFontStyle") && field == "justify" &&
      wire.find("\"\"") != std::string::npos) {
    auto slots = splitStringList(wire);
    // §15.2.2.3: preserve the major and minor positions when an author
    // uses an empty string for that position's default.
    const bool defaultMajor = !slots.empty() && slots[0].empty();
    const bool defaultMinor = slots.size() >= 2 && slots[1].empty();
    if (defaultMajor || defaultMinor) {
      if (defaultMajor) slots[0] = "BEGIN";
      if (defaultMinor) slots[1] = "FIRST";
      return stripEnumQuotes(fmtMFString(slots));
    }
  }
  return stripEnumQuotes(wire);
}

bool isMF(X3DFieldType type) {
  switch (type) {
  case X3DFieldType::MFBool:
  case X3DFieldType::MFColor:
  case X3DFieldType::MFColorRGBA:
  case X3DFieldType::MFDouble:
  case X3DFieldType::MFFloat:
  case X3DFieldType::MFImage:
  case X3DFieldType::MFInt32:
  case X3DFieldType::MFMatrix3d:
  case X3DFieldType::MFMatrix3f:
  case X3DFieldType::MFMatrix4d:
  case X3DFieldType::MFMatrix4f:
  case X3DFieldType::MFRotation:
  case X3DFieldType::MFString:
  case X3DFieldType::MFTime:
  case X3DFieldType::MFVec2d:
  case X3DFieldType::MFVec2f:
  case X3DFieldType::MFVec3d:
  case X3DFieldType::MFVec3f:
  case X3DFieldType::MFVec4d:
  case X3DFieldType::MFVec4f:
  case X3DFieldType::MFQuaternion:
  case X3DFieldType::MFEnum:
    return true;
  default:
    return false;
  }
}

namespace {

template <typename T>
  requires std::is_integral_v<T>
void appendNumber(std::string &out, T value) {
  char buffer[32];
  const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
  out.append(buffer, result.ptr - buffer);
}

template <typename T>
  requires std::is_floating_point_v<T>
void appendNumber(std::string &out, T value) {
  if (value == 0 && std::signbit(value)) {
    out += "-0";
    return;
  }
  if (std::fabs(value) < T(1e15) && value == static_cast<long long>(value)) {
    appendNumber(out, static_cast<long long>(value));
    return;
  }
  // Use the shortest round-trip spelling with a locale-independent point.
  char buffer[32];
  const auto [end, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                       std::chars_format::general);
  if (ec == std::errc()) {
    out.append(buffer, end - buffer);
    return;
  }
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os.precision(std::numeric_limits<T>::max_digits10);
  os << value;
  out += std::move(os).str();
}

template <typename T, typename... Rest>
void appendTuple(std::string &out, T first, Rest... rest) {
  appendNumber(out, first);
  ((out += ' ', appendNumber(out, rest)), ...);
}

template <typename... T>
std::string formatTuple(T... values) {
  std::string out;
  appendTuple(out, values...);
  return out;
}

template <typename T>
void appendRoundedNumber(std::string &out, std::string_view text, int digits) {
  const auto mantissa = text.substr(0, text.find('e'));
  const auto first = mantissa.find_first_not_of("-0.");
  if (first == std::string_view::npos) {
    out += '0';
    return;
  }
  const auto last = mantissa.find_last_not_of("0.");
  const auto significant = mantissa.substr(first, last - first + 1);
  const auto count =
      significant.size() - (significant.find('.') != std::string_view::npos);
  if (count <= static_cast<std::size_t>(digits)) {
    out += text;
    return;
  }

  // Recover the original float or double from its round-trip spelling before
  // rounding. Rounding the decimal as a double could move a float across a tie.
  T value{};
  const auto parsed = fromChars(text.data(), text.data() + text.size(), value);
  if (parsed.ec == std::errc{}) {
    std::array<char, 32> buf;
    // General format drops trailing fractional zeros and the empty point.
    const auto [end, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), value,
                                        std::chars_format::general, digits);
    if (ec == std::errc{}) {
      const std::string_view rounded(buf.data(), end);
      out += rounded == "-0" ? "0" : rounded;
      return;
    }
  }
  out += text;
}

} // namespace

std::string fmtFloat(float v) { return formatTuple(v); }

std::string fmtDouble(double v) { return formatTuple(v); }

std::string fmtBool(bool b) { return b ? "true" : "false"; }

namespace {

class FieldTokens {
public:
  explicit FieldTokens(std::string_view text) : rest_(text) {}

  std::string_view next() {
    while (!rest_.empty() && separator(rest_.front())) rest_.remove_prefix(1);
    std::size_t length = 0;
    while (length < rest_.size() && !separator(rest_[length])) ++length;
    const auto token = rest_.substr(0, length);
    rest_.remove_prefix(length);
    return token;
  }

private:
  static bool separator(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',';
  }
  std::string_view rest_;
};

template <typename T> T parseReal(std::string_view text) {
  if (text.empty()) return 0;
  const char *begin = text.data();
  const char *end = begin + text.size();
  while (begin < end &&
         (*begin == ' ' || *begin == '\t' || *begin == '\n' || *begin == '\r'))
    ++begin;
  // ISO/IEC 19776-2 A.4 permits an optional leading plus sign.
  if (begin < end && *begin == '+') {
    ++begin;
    if (begin < end && *begin == '-') return 0;
  }
  T value{};
  const auto [ptr, error] = fromChars(begin, end, value);
  // Syntax diagnostics report non-finite values separately.
  return error == std::errc{} && std::isfinite(value) ? value : T{};
}

// Decode flat arrays without making a string object for each component. The
// permissive reader drops a partial final tuple and reports it separately.
template <typename Tuple, typename Number, std::size_t... I>
std::any readRealTuples(std::string_view wire, std::index_sequence<I...>) {
  FieldTokens tokens(wire);
  std::vector<Tuple> values;
  std::array<Number, sizeof...(I)> components{};
  while (true) {
    for (auto &component : components) {
      const auto token = tokens.next();
      if (token.empty()) return std::any(std::move(values));
      component = parseReal<Number>(token);
    }
    values.push_back(Tuple{components[I]...});
  }
}

} // namespace

std::vector<std::string> tokenize(const std::string &s) {
  FieldTokens cursor(s);
  std::vector<std::string> out;
  for (auto token = cursor.next(); !token.empty(); token = cursor.next())
    out.emplace_back(token);
  return out;
}

float parseFloat(const std::string &s) { return parseReal<float>(s); }

double parseDouble(const std::string &s) { return parseReal<double>(s); }

double parseUnitConversionFactor(const std::string &s) {
  const char *begin = s.data();
  const char *end = begin + s.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(*begin))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(end[-1]))) --end;
  if (begin < end && *begin == '+') ++begin;
  double value = 0.0;
  const auto [parsed, error] = fromChars(begin, end, value);
  if (begin == end || error != std::errc{} || parsed != end ||
      !std::isfinite(value) || value <= 0.0)
    throw std::runtime_error("UNIT conversionFactor must be finite and positive, not '" +
                             s.substr(0, 40) + "'");
  return value;
}

namespace {

// A sign and at most nine decimal digits cannot overflow int, so such a token
// needs no general from_chars call. Anything else returns nullopt.
std::optional<int> shortDecimal(std::string_view t) {
  std::size_t i = 0;
  const bool negative = !t.empty() && t[0] == '-';
  if (!t.empty() && (t[0] == '+' || t[0] == '-')) i = 1;
  const std::size_t digits = t.size() - i;
  if (digits == 0 || digits > 9) return std::nullopt;
  int v = 0;
  for (; i < t.size(); ++i) {
    const unsigned d = static_cast<unsigned char>(t[i]) - unsigned('0');
    if (d > 9) return std::nullopt;
    v = v * 10 + static_cast<int>(d);
  }
  return negative ? -v : v;
}

// The integer `s` starts with, or nullopt when it starts with none or with one
// outside the int range.
std::optional<int> leadingInt(std::string_view s) {
  if (const auto v = shortDecimal(s)) return *v;
  const char *begin = s.data();
  const char *end = begin + s.size();
  while (begin < end &&
         (*begin == ' ' || *begin == '\t' || *begin == '\n' || *begin == '\r'))
    ++begin;
  const bool negative = begin < end && *begin == '-';
  if (begin < end && (*begin == '+' || *begin == '-')) ++begin;
  // ISO/IEC 19776-1/-2 5.8 permits decimal and hexadecimal integers.
  int base = 10;
  if (end - begin >= 2 && begin[0] == '0' &&
      (begin[1] == 'x' || begin[1] == 'X')) {
    begin += 2;
    base = 16;
  }
  std::uint64_t v = 0;
  auto [ptr, ec] = std::from_chars(begin, end, v, base);
  if (ec != std::errc{} ||
      v > static_cast<std::uint64_t>(std::numeric_limits<int>::max()) + negative)
    return std::nullopt;
  return negative ? static_cast<int>(-static_cast<std::int64_t>(v))
                  : static_cast<int>(v);
}

// MF decoders: count first (the meter has already bounded the count), then
// decode each token in place without a string per token.
std::size_t countTokens(std::string_view s) {
  FieldTokens cursor(s);
  std::size_t n = 0;
  while (!cursor.next().empty()) ++n;
  return n;
}

template <typename T, typename Decode>
std::any readScalars(std::string_view s, Decode decode) {
  std::vector<T> vec;
  vec.reserve(countTokens(s));
  FieldTokens cursor(s);
  for (auto token = cursor.next(); !token.empty(); token = cursor.next())
    vec.push_back(decode(token));
  return std::any(std::move(vec));
}

} // namespace

int parseIntView(std::string_view s) { return leadingInt(s).value_or(0); }

int parseInt(const std::string &s) { return parseIntView(s); }

std::vector<std::string> parseMFString(const std::string &s) {
  if (isUnquotedMFString(s)) return {std::string(trimWhiteSpace(s))};
  return splitStringList(s);
}

std::string fmtMFString(const std::vector<std::string> &v) {
  std::string out;
  for (std::size_t i = 0; i < v.size(); ++i) {
    if (i)
      out += ' ';
    out += '"';
    for (char c : v[i]) {
      if (c == '"' || c == '\\')
        out += '\\';
      out += c;
    }
    out += '"';
  }
  return out;
}

std::string fmtImage(const SFImage &img) {
  std::string out = std::to_string(img.width) + " " +
                    std::to_string(img.height) + " " +
                    std::to_string(img.numComponents);
  const int nc = img.numComponents;
  const std::size_t pixels =
      (nc > 0) ? (img.data.size() / static_cast<std::size_t>(nc)) : 0;
  for (std::size_t p = 0; p < pixels; ++p) {
    unsigned long packed = 0;
    for (int b = 0; b < nc; ++b) {
      packed = (packed << 8) | static_cast<unsigned long>(img.data[p * nc + b]);
    }
    out += ' ';
    out += std::to_string(packed);
  }
  return out;
}

unsigned long parseImagePixel(const std::string &tok) {
  const char *begin = tok.c_str();
  const char *end = begin + tok.size();
  int base = 10;
  if (tok.size() > 2 && tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X')) {
    begin += 2;
    base = 16;
  }
  unsigned long v = 0;
  std::from_chars(begin, end, v, base);
  return v;
}

SFImage parseImageFrom(const std::vector<std::string> &t, std::size_t &i) {
  SFImage img{0, 0, 0, {}};
  if (i < t.size())
    img.width = parseInt(t[i++]);
  if (i < t.size())
    img.height = parseInt(t[i++]);
  if (i < t.size())
    img.numComponents = parseInt(t[i++]);
  // X3D §5.3.6 caps numComponents at [0,4]. Clamp before unpacking to bound
  // the output byte count and keep shifts in range; tokens bound the pixel loop.
  const int nc = std::clamp(img.numComponents, 0, 4);
  img.numComponents = nc;
  const std::size_t pixels = static_cast<std::size_t>(img.width) *
                             static_cast<std::size_t>(img.height);
  for (std::size_t p = 0; p < pixels && i < t.size(); ++p) {
    unsigned long packed = parseImagePixel(t[i++]);
    for (int b = nc - 1; b >= 0; --b) {
      img.data.push_back(static_cast<unsigned char>(
          (packed >> (8u * static_cast<unsigned>(b))) & 0xFFu));
    }
  }
  return img;
}

SFImage parseImage(const std::string &s) {
  auto t = tokenize(s);
  std::size_t i = 0;
  return parseImageFrom(t, i);
}

std::string formatValue(X3DFieldType type, const std::any &v) {
  switch (type) {
  case X3DFieldType::SFBool:
    return fmtBool(std::any_cast<SFBool>(v));
  case X3DFieldType::SFInt32:
    return std::to_string(std::any_cast<int>(v));
  case X3DFieldType::SFFloat:
    return fmtFloat(std::any_cast<float>(v));
  case X3DFieldType::SFDouble:
  case X3DFieldType::SFTime:
    return fmtDouble(std::any_cast<double>(v));
  case X3DFieldType::SFString:
    return std::any_cast<std::string>(v);
  case X3DFieldType::SFColor: {
    auto c = std::any_cast<SFColor>(v);
    return formatTuple(c.r, c.g, c.b);
  }
  case X3DFieldType::SFColorRGBA: {
    auto c = std::any_cast<SFColorRGBA>(v);
    return formatTuple(c.r, c.g, c.b, c.a);
  }
  case X3DFieldType::SFVec2f: {
    auto p = std::any_cast<SFVec2f>(v);
    return formatTuple(p.x, p.y);
  }
  case X3DFieldType::SFVec2d: {
    auto p = std::any_cast<SFVec2d>(v);
    return formatTuple(p.x, p.y);
  }
  case X3DFieldType::SFVec3f: {
    auto p = std::any_cast<SFVec3f>(v);
    return formatTuple(p.x, p.y, p.z);
  }
  case X3DFieldType::SFVec3d: {
    auto p = std::any_cast<SFVec3d>(v);
    return formatTuple(p.x, p.y, p.z);
  }
  case X3DFieldType::SFVec4f: {
    auto p = std::any_cast<SFVec4f>(v);
    return formatTuple(p.x, p.y, p.z, p.w);
  }
  case X3DFieldType::SFVec4d: {
    auto p = std::any_cast<SFVec4d>(v);
    return formatTuple(p.x, p.y, p.z, p.w);
  }
  case X3DFieldType::SFQuaternion: {
    auto p = std::any_cast<SFQuaternion>(v);
    return formatTuple(p.x, p.y, p.z, p.w);
  }
  case X3DFieldType::SFRotation: {
    auto r = std::any_cast<SFRotation>(v);
    return formatTuple(r.x, r.y, r.z, r.angle);
  }
  case X3DFieldType::MFBool: {
    const auto &vec = std::any_cast<std::vector<bool>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      out += vec[i] ? "true" : "false";
    }
    return out;
  }
  case X3DFieldType::MFInt32: {
    const auto &vec = std::any_cast<std::vector<int>>(v);
    std::string out;
    if (!vec.empty()) out.reserve(2 * vec.size() - 1);
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendNumber(out, vec[i]);
    }
    return out;
  }
  case X3DFieldType::MFFloat: {
    const auto &vec = std::any_cast<std::vector<float>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendNumber(out, vec[i]);
    }
    return out;
  }
  case X3DFieldType::MFDouble:
  case X3DFieldType::MFTime: {
    const auto &vec = std::any_cast<std::vector<double>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendNumber(out, vec[i]);
    }
    return out;
  }
  case X3DFieldType::MFString:
    return fmtMFString(std::any_cast<std::vector<std::string>>(v));
  case X3DFieldType::MFColor: {
    const auto &vec = std::any_cast<std::vector<SFColor>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].r, vec[i].g, vec[i].b);
    }
    return out;
  }
  case X3DFieldType::MFColorRGBA: {
    const auto &vec = std::any_cast<std::vector<SFColorRGBA>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].r, vec[i].g, vec[i].b, vec[i].a);
    }
    return out;
  }
  case X3DFieldType::MFVec2f: {
    const auto &vec = std::any_cast<std::vector<SFVec2f>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y);
    }
    return out;
  }
  case X3DFieldType::MFVec3f: {
    const auto &vec = std::any_cast<std::vector<SFVec3f>>(v);
    std::string out;
    if (!vec.empty()) out.reserve(6 * vec.size() - 1);
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y, vec[i].z);
    }
    return out;
  }
  case X3DFieldType::MFVec2d: {
    const auto &vec = std::any_cast<std::vector<SFVec2d>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y);
    }
    return out;
  }
  case X3DFieldType::MFVec3d: {
    const auto &vec = std::any_cast<std::vector<SFVec3d>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y, vec[i].z);
    }
    return out;
  }
  case X3DFieldType::MFVec4f: {
    const auto &vec = std::any_cast<std::vector<SFVec4f>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y, vec[i].z, vec[i].w);
    }
    return out;
  }
  case X3DFieldType::MFVec4d: {
    const auto &vec = std::any_cast<std::vector<SFVec4d>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y, vec[i].z, vec[i].w);
    }
    return out;
  }
  case X3DFieldType::MFQuaternion: {
    const auto &vec = std::any_cast<std::vector<SFQuaternion>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y, vec[i].z, vec[i].w);
    }
    return out;
  }
  case X3DFieldType::MFRotation: {
    const auto &vec = std::any_cast<std::vector<SFRotation>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      appendTuple(out, vec[i].x, vec[i].y, vec[i].z, vec[i].angle);
    }
    return out;
  }
  case X3DFieldType::SFMatrix3f:
    return fmtMatrixF<SFMatrix3f, 3>(std::any_cast<SFMatrix3f>(v));
  case X3DFieldType::SFMatrix4f:
    return fmtMatrixF<SFMatrix4f, 4>(std::any_cast<SFMatrix4f>(v));
  case X3DFieldType::SFMatrix3d:
    return fmtMatrixD<SFMatrix3d, 3>(std::any_cast<SFMatrix3d>(v));
  case X3DFieldType::SFMatrix4d:
    return fmtMatrixD<SFMatrix4d, 4>(std::any_cast<SFMatrix4d>(v));
  case X3DFieldType::MFMatrix3f: {
    const auto &vec = std::any_cast<std::vector<SFMatrix3f>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      out += fmtMatrixF<SFMatrix3f, 3>(vec[i]);
    }
    return out;
  }
  case X3DFieldType::MFMatrix4f: {
    const auto &vec = std::any_cast<std::vector<SFMatrix4f>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      out += fmtMatrixF<SFMatrix4f, 4>(vec[i]);
    }
    return out;
  }
  case X3DFieldType::MFMatrix3d: {
    const auto &vec = std::any_cast<std::vector<SFMatrix3d>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      out += fmtMatrixD<SFMatrix3d, 3>(vec[i]);
    }
    return out;
  }
  case X3DFieldType::MFMatrix4d: {
    const auto &vec = std::any_cast<std::vector<SFMatrix4d>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      out += fmtMatrixD<SFMatrix4d, 4>(vec[i]);
    }
    return out;
  }
  case X3DFieldType::SFImage:
    return fmtImage(std::any_cast<SFImage>(v));
  case X3DFieldType::MFImage: {
    const auto &vec = std::any_cast<std::vector<SFImage>>(v);
    std::string out;
    for (std::size_t i = 0; i < vec.size(); ++i) {
      if (i)
        out += ' ';
      out += fmtImage(vec[i]);
    }
    return out;
  }
  // Node fields are structural; enum fields use the string thunks.
  default:
    return "";
  }
}

std::string formatValue(X3DFieldType type, const std::any &v,
                        const WriterOptions &options) {
  if (!options.significantDigits)
    return formatValue(type, v);
  const int digits = *options.significantDigits;
  if (digits < 1 || digits > 17)
    throw std::invalid_argument("significantDigits must be between 1 and 17");

  bool useDouble = false;
  switch (type) {
  case X3DFieldType::SFDouble:
  case X3DFieldType::MFDouble:
  case X3DFieldType::SFVec2d:
  case X3DFieldType::MFVec2d:
  case X3DFieldType::SFVec3d:
  case X3DFieldType::MFVec3d:
  case X3DFieldType::SFVec4d:
  case X3DFieldType::MFVec4d:
  case X3DFieldType::SFMatrix3d:
  case X3DFieldType::MFMatrix3d:
  case X3DFieldType::SFMatrix4d:
  case X3DFieldType::MFMatrix4d:
    useDouble = true;
    break;
  case X3DFieldType::SFFloat:
  case X3DFieldType::MFFloat:
  case X3DFieldType::SFVec2f:
  case X3DFieldType::MFVec2f:
  case X3DFieldType::SFVec3f:
  case X3DFieldType::MFVec3f:
  case X3DFieldType::SFVec4f:
  case X3DFieldType::MFVec4f:
  case X3DFieldType::SFRotation:
  case X3DFieldType::MFRotation:
  case X3DFieldType::SFColor:
  case X3DFieldType::MFColor:
  case X3DFieldType::SFColorRGBA:
  case X3DFieldType::MFColorRGBA:
  case X3DFieldType::SFMatrix3f:
  case X3DFieldType::MFMatrix3f:
  case X3DFieldType::SFMatrix4f:
  case X3DFieldType::MFMatrix4f:
    break;
  default:
    return formatValue(type, v);
  }

  const std::string wire = formatValue(type, v);
  std::string out;
  out.reserve(wire.size());
  for (std::size_t start = 0; start < wire.size();) {
    const auto end = wire.find(' ', start);
    const auto token = std::string_view(wire).substr(start, end - start);
    if (start != 0)
      out += ' ';
    if (useDouble)
      appendRoundedNumber<double>(out, token, digits);
    else
      appendRoundedNumber<float>(out, token, digits);
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return out;
}

namespace {
// Field elements for ParseLimits::maxFieldElements: characters of a string
// value, otherwise whitespace- or comma-separated tokens.
std::size_t fieldElements(X3DFieldType type, const std::string &s) {
  if (type == X3DFieldType::SFString || type == X3DFieldType::MFString) return s.size();
  std::size_t tokens = 0;
  bool inToken = false;
  for (const char c : s) {
    const bool separator = c == ',' || c == ' ' || (c >= '\t' && c <= '\r');
    tokens += !separator && !inToken;
    inToken = !separator;
  }
  return tokens;
}
} // namespace

// `text` in any letter case is `word`: Python writes True and False.
static bool isWord(std::string_view text, std::string_view word) {
  return std::ranges::equal(text, word, [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a) == b; });
}

std::any parseValue(X3DFieldType type, const std::string &s) {
  if (parse_meter::active()) parse_meter::checkFieldElements(fieldElements(type, s));
  switch (type) {
  case X3DFieldType::SFBool:
  {
    const std::string_view t = trimWhiteSpace(s);
    return std::any(SFBool(isWord(t, "true") || t == "1"));
  }
  case X3DFieldType::SFInt32:
    return std::any(parseInt(s));
  case X3DFieldType::SFFloat:
    return std::any(parseFloat(s));
  case X3DFieldType::SFDouble:
  case X3DFieldType::SFTime:
    return std::any(parseDouble(s));
  case X3DFieldType::SFString:
    return std::any(s);
  case X3DFieldType::SFColor: {
    auto t = tokenize(s);
    SFColor c{0, 0, 0};
    if (t.size() > 0)
      c.r = parseFloat(t[0]);
    if (t.size() > 1)
      c.g = parseFloat(t[1]);
    if (t.size() > 2)
      c.b = parseFloat(t[2]);
    return std::any(c);
  }
  case X3DFieldType::SFColorRGBA: {
    auto t = tokenize(s);
    SFColorRGBA c{0, 0, 0, 0};
    if (t.size() > 0)
      c.r = parseFloat(t[0]);
    if (t.size() > 1)
      c.g = parseFloat(t[1]);
    if (t.size() > 2)
      c.b = parseFloat(t[2]);
    if (t.size() > 3)
      c.a = parseFloat(t[3]);
    return std::any(c);
  }
  case X3DFieldType::SFVec2f: {
    auto t = tokenize(s);
    SFVec2f p{0, 0};
    if (t.size() > 0)
      p.x = parseFloat(t[0]);
    if (t.size() > 1)
      p.y = parseFloat(t[1]);
    return std::any(p);
  }
  case X3DFieldType::SFVec2d: {
    auto t = tokenize(s);
    SFVec2d p{0, 0};
    if (t.size() > 0)
      p.x = parseDouble(t[0]);
    if (t.size() > 1)
      p.y = parseDouble(t[1]);
    return std::any(p);
  }
  case X3DFieldType::SFVec3f: {
    auto t = tokenize(s);
    SFVec3f p{0, 0, 0};
    if (t.size() > 0)
      p.x = parseFloat(t[0]);
    if (t.size() > 1)
      p.y = parseFloat(t[1]);
    if (t.size() > 2)
      p.z = parseFloat(t[2]);
    return std::any(p);
  }
  case X3DFieldType::SFVec3d: {
    auto t = tokenize(s);
    SFVec3d p{0, 0, 0};
    if (t.size() > 0)
      p.x = parseDouble(t[0]);
    if (t.size() > 1)
      p.y = parseDouble(t[1]);
    if (t.size() > 2)
      p.z = parseDouble(t[2]);
    return std::any(p);
  }
  case X3DFieldType::SFVec4f: {
    auto t = tokenize(s);
    SFVec4f p{0, 0, 0, 0};
    if (t.size() > 0)
      p.x = parseFloat(t[0]);
    if (t.size() > 1)
      p.y = parseFloat(t[1]);
    if (t.size() > 2)
      p.z = parseFloat(t[2]);
    if (t.size() > 3)
      p.w = parseFloat(t[3]);
    return std::any(p);
  }
  case X3DFieldType::SFVec4d: {
    auto t = tokenize(s);
    SFVec4d p{0, 0, 0, 0};
    if (t.size() > 0)
      p.x = parseDouble(t[0]);
    if (t.size() > 1)
      p.y = parseDouble(t[1]);
    if (t.size() > 2)
      p.z = parseDouble(t[2]);
    if (t.size() > 3)
      p.w = parseDouble(t[3]);
    return std::any(p);
  }
  case X3DFieldType::SFQuaternion: {
    auto t = tokenize(s);
    SFQuaternion p{0, 0, 0, 0};
    if (t.size() > 0)
      p.x = parseDouble(t[0]);
    if (t.size() > 1)
      p.y = parseDouble(t[1]);
    if (t.size() > 2)
      p.z = parseDouble(t[2]);
    if (t.size() > 3)
      p.w = parseDouble(t[3]);
    return std::any(p);
  }
  case X3DFieldType::SFRotation: {
    auto t = tokenize(s);
    SFRotation r{0, 0, 1, 0};
    if (t.size() > 0)
      r.x = parseFloat(t[0]);
    if (t.size() > 1)
      r.y = parseFloat(t[1]);
    if (t.size() > 2)
      r.z = parseFloat(t[2]);
    if (t.size() > 3)
      r.angle = parseFloat(t[3]);
    return std::any(r);
  }
  case X3DFieldType::MFBool:
    return readScalars<bool>(s, [](std::string_view x) {
      return isWord(x, "true") || x == "1";
    });
  case X3DFieldType::MFInt32:
    return readScalars<int>(s, parseIntView);
  case X3DFieldType::MFFloat:
    return readScalars<float>(s, parseReal<float>);
  case X3DFieldType::MFDouble:
  case X3DFieldType::MFTime:
    return readScalars<double>(s, parseReal<double>);
  case X3DFieldType::MFString:
    return std::any(parseMFString(s));
  case X3DFieldType::MFColor:
    return readRealTuples<SFColor, float>(s, std::make_index_sequence<3>{});
  case X3DFieldType::MFColorRGBA:
    return readRealTuples<SFColorRGBA, float>(s, std::make_index_sequence<4>{});
  case X3DFieldType::MFVec2f:
    return readRealTuples<SFVec2f, float>(s, std::make_index_sequence<2>{});
  case X3DFieldType::MFVec2d:
    return readRealTuples<SFVec2d, double>(s, std::make_index_sequence<2>{});
  case X3DFieldType::MFVec3f:
    return readRealTuples<SFVec3f, float>(s, std::make_index_sequence<3>{});
  case X3DFieldType::MFVec3d:
    return readRealTuples<SFVec3d, double>(s, std::make_index_sequence<3>{});
  case X3DFieldType::MFVec4f:
    return readRealTuples<SFVec4f, float>(s, std::make_index_sequence<4>{});
  case X3DFieldType::MFVec4d:
    return readRealTuples<SFVec4d, double>(s, std::make_index_sequence<4>{});
  case X3DFieldType::MFQuaternion: {
    auto t = tokenize(s);
    std::vector<SFQuaternion> vec;
    for (std::size_t i = 0; i + 4 <= t.size(); i += 4)
      vec.push_back({parseDouble(t[i]), parseDouble(t[i + 1]),
                     parseDouble(t[i + 2]), parseDouble(t[i + 3])});
    return std::any(vec);
  }
  case X3DFieldType::MFRotation: {
    auto t = tokenize(s);
    std::vector<SFRotation> vec;
    for (std::size_t i = 0; i + 4 <= t.size(); i += 4)
      vec.push_back({parseFloat(t[i]), parseFloat(t[i + 1]),
                     parseFloat(t[i + 2]), parseFloat(t[i + 3])});
    return std::any(vec);
  }
  case X3DFieldType::SFMatrix3f:
    return std::any(parseMatrixF<SFMatrix3f, 3>(s));
  case X3DFieldType::SFMatrix4f:
    return std::any(parseMatrixF<SFMatrix4f, 4>(s));
  case X3DFieldType::SFMatrix3d:
    return std::any(parseMatrixD<SFMatrix3d, 3>(s));
  case X3DFieldType::SFMatrix4d:
    return std::any(parseMatrixD<SFMatrix4d, 4>(s));
  case X3DFieldType::MFMatrix3f: {
    auto t = tokenize(s);
    std::vector<SFMatrix3f> vec;
    for (std::size_t i = 0; i + 9 <= t.size(); i += 9) {
      SFMatrix3f m{};
      for (int k = 0; k < 9; ++k)
        m.matrix[k / 3][k % 3] = parseFloat(t[i + k]);
      vec.push_back(m);
    }
    return std::any(vec);
  }
  case X3DFieldType::MFMatrix4f: {
    auto t = tokenize(s);
    std::vector<SFMatrix4f> vec;
    for (std::size_t i = 0; i + 16 <= t.size(); i += 16) {
      SFMatrix4f m{};
      for (int k = 0; k < 16; ++k)
        m.matrix[k / 4][k % 4] = parseFloat(t[i + k]);
      vec.push_back(m);
    }
    return std::any(vec);
  }
  case X3DFieldType::MFMatrix3d: {
    auto t = tokenize(s);
    std::vector<SFMatrix3d> vec;
    for (std::size_t i = 0; i + 9 <= t.size(); i += 9) {
      SFMatrix3d m{};
      for (int k = 0; k < 9; ++k)
        m.matrix[k / 3][k % 3] = parseDouble(t[i + k]);
      vec.push_back(m);
    }
    return std::any(vec);
  }
  case X3DFieldType::MFMatrix4d: {
    auto t = tokenize(s);
    std::vector<SFMatrix4d> vec;
    for (std::size_t i = 0; i + 16 <= t.size(); i += 16) {
      SFMatrix4d m{};
      for (int k = 0; k < 16; ++k)
        m.matrix[k / 4][k % 4] = parseDouble(t[i + k]);
      vec.push_back(m);
    }
    return std::any(vec);
  }
  case X3DFieldType::SFImage:
    return std::any(parseImage(s));
  case X3DFieldType::MFImage: {
    auto t = tokenize(s);
    std::vector<SFImage> vec;
    std::size_t i = 0;
    while (i < t.size())
      vec.push_back(parseImageFrom(t, i));
    return std::any(vec);
  }
  default:
    return std::any{};
  }
}

std::any typedFieldValue(X3DFieldType type, const std::any &v) {
  if (type != X3DFieldType::SFString)
    if (const auto *text = std::any_cast<std::string>(&v))
      return parseValue(type, *text);
  return v;
}

namespace {

thread_local std::vector<ValueDiagnostic> *activeValueSink = nullptr;
thread_local std::uint32_t activeValueLine = 0;

std::string_view trimSpace(std::string_view v) {
  const auto plain = [](char c) {
    const auto u = static_cast<unsigned char>(c);
    return u > ' ' && u < 0x7F;
  };
  if (!v.empty() && plain(v.front()) && plain(v.back())) return v;
  while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front())))
    v.remove_prefix(1);
  while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back())))
    v.remove_suffix(1);
  return v;
}

// Halfway from the largest float to the next power of two. A smaller number
// still rounds to a finite float: the shortest text for the largest float,
// 3.4028235e+38, is above it.
constexpr double kFloatOverflow = 0x1.ffffffp127;

bool isFloatToken(std::string_view t, double *parsed = nullptr) {
  const char *begin = t.data(), *end = t.data() + t.size();
  // from_chars accepts a leading '-' itself; skip an optional '+' by hand.
  if (begin < end && *begin == '+') {
    ++begin;
    if (begin < end && *begin == '-') return false;
  }
  if (begin == end) return false;
  double v = 0.0;
  auto [ptr, ec] = fromChars(begin, end, v);
  if (parsed) *parsed = v;
  return ec == std::errc{} && ptr == end && std::isfinite(v);
}

bool isIntToken(std::string_view t) {
  if (shortDecimal(t)) return true;
  const char *begin = t.data(), *end = t.data() + t.size();
  const bool negative = begin < end && *begin == '-';
  if (begin < end && (*begin == '+' || negative)) ++begin;
  int base = 10;
  if (end - begin >= 2 && begin[0] == '0' && (begin[1] == 'x' || begin[1] == 'X')) {
    begin += 2;
    base = 16;
  }
  if (begin == end) return false;
  std::uint64_t v = 0;
  auto [ptr, ec] = std::from_chars(begin, end, v, base);
  return ec == std::errc{} && ptr == end &&
         v <= static_cast<std::uint64_t>(std::numeric_limits<int>::max()) + negative;
}

bool isBoolToken(std::string_view t) {
  return t == "true" || t == "false" || t == "TRUE" || t == "FALSE";
}

enum class TokenKind { Float, Int, Bool };

// Tuple width and token kind for the checked types; width 0 = not checked.
struct Shape {
  std::size_t width = 0;
  bool multiple = false;
  TokenKind kind = TokenKind::Float;
};

Shape shapeOf(X3DFieldType type) {
  using T = X3DFieldType;
  switch (type) {
  case T::SFBool: return {1, false, TokenKind::Bool};
  case T::SFInt32: return {1, false, TokenKind::Int};
  case T::SFFloat: case T::SFDouble: case T::SFTime: return {1, false};
  case T::SFVec2f: case T::SFVec2d: return {2, false};
  case T::SFColor: case T::SFVec3f: case T::SFVec3d: return {3, false};
  case T::SFColorRGBA: case T::SFVec4f: case T::SFVec4d: case T::SFQuaternion:
  case T::SFRotation:
    return {4, false};
  case T::SFMatrix3f: case T::SFMatrix3d: return {9, false};
  case T::SFMatrix4f: case T::SFMatrix4d: return {16, false};
  case T::MFBool: return {1, true, TokenKind::Bool};
  case T::MFInt32: return {1, true, TokenKind::Int};
  case T::MFFloat: case T::MFDouble: case T::MFTime: return {1, true};
  case T::MFVec2f: case T::MFVec2d: return {2, true};
  case T::MFColor: case T::MFVec3f: case T::MFVec3d: return {3, true};
  case T::MFColorRGBA: case T::MFVec4f: case T::MFVec4d: case T::MFQuaternion:
  case T::MFRotation:
    return {4, true};
  case T::MFMatrix3f: case T::MFMatrix3d: return {9, true};
  case T::MFMatrix4f: case T::MFMatrix4d: return {16, true};
  default: return {};
  }
}

// Types stored as float: a token beyond float range cannot be kept.
bool isFloatType(X3DFieldType t) {
  using T = X3DFieldType;
  switch (t) {
  case T::SFFloat: case T::MFFloat: case T::SFVec2f: case T::MFVec2f: case T::SFVec3f:
  case T::MFVec3f: case T::SFVec4f: case T::MFVec4f: case T::SFColor: case T::MFColor:
  case T::SFColorRGBA: case T::MFColorRGBA: case T::SFRotation: case T::MFRotation:
  case T::SFMatrix3f: case T::MFMatrix3f: case T::SFMatrix4f: case T::MFMatrix4f:
    return true;
  default: return false;
  }
}

const char *kindName(TokenKind k) {
  switch (k) {
  case TokenKind::Int: return "an integer";
  case TokenKind::Bool: return "true or false";
  default: return "a number";
  }
}

} // namespace

std::optional<std::string> checkValueSyntax(X3DFieldType type,
                                            const std::string &s) {
  const Shape shape = shapeOf(type);
  if (shape.width == 0) return std::nullopt;
  const bool floatType = isFloatType(type);
  FieldTokens tokens(s);
  std::size_t n = 0;
  for (auto token = tokens.next(); !token.empty(); token = tokens.next(), ++n) {
    const std::string_view t = trimSpace(token);
    double value = 0.0;
    const bool ok = shape.kind == TokenKind::Int    ? isIntToken(t)
                    : shape.kind == TokenKind::Bool ? isBoolToken(t)
                                                    : isFloatToken(t, &value);
    if (!ok)
      return "'" + std::string(t) + "' is not " + kindName(shape.kind);
    // A valid float token parses to the same finite double here.
    if (floatType && std::fabs(value) >= kFloatOverflow)
      return "'" + std::string(t) + "' is outside float range";
  }
  if (!shape.multiple && n != shape.width)
    return "expected " + std::to_string(shape.width) +
           (shape.width == 1 ? " value" : " values") + ", got " +
           std::to_string(n);
  if (shape.multiple && shape.width > 1 && n % shape.width != 0) {
    const std::size_t extra = n % shape.width;
    return std::to_string(n) + (n == 1 ? " value" : " values") + " is not a multiple of " +
           std::to_string(shape.width) + "; the trailing " +
           std::to_string(extra) + (extra == 1 ? " value is" : " values are") +
           " dropped";
  }
  return std::nullopt;
}

std::string ValueDiagnostic::message() const {
  std::string where = node.empty() ? field : node + "." + field;
  return where + "=\"" + value + "\": " + problem +
         (line != 0 ? " (line " + std::to_string(line) + ")" : std::string());
}

ValueDiagnosticScope::ValueDiagnosticScope(std::vector<ValueDiagnostic> &sink)
    : previous_(activeValueSink) {
  activeValueSink = &sink;
}

ValueDiagnosticScope::~ValueDiagnosticScope() { activeValueSink = previous_; }

static void recordValueDiagnostic(const std::string &node, const std::string &field,
                                  const std::string &wire, std::string problem,
                                  bool preserved = false) {
  if (!activeValueSink) return;
  std::string shown = wire.size() > 64 ? wire.substr(0, 61) + "..." : wire;
  activeValueSink->push_back({node, field, std::move(shown), std::move(problem), activeValueLine, preserved});
}

void setValueDiagnosticLine(std::uint32_t line) noexcept { activeValueLine = line; }

std::size_t valueDiagnosticCount() noexcept { return activeValueSink ? activeValueSink->size() : 0; }

void truncateValueDiagnostics(std::size_t count) {
  if (activeValueSink && activeValueSink->size() > count)
    activeValueSink->erase(activeValueSink->begin() + static_cast<std::ptrdiff_t>(count), activeValueSink->end());
}

static std::string enumChoices(const FieldInfo &field) {
  constexpr std::size_t shown = 8;
  std::string list;
  for (std::size_t i = 0; i < field.enumTokens.size() && i < shown; ++i)
    list += (i ? ", " : "") + std::string(field.enumTokens[i]);
  if (field.enumTokens.size() > shown) list += ", ...";
  return list;
}

void noteEnumValue(const std::string &node, const FieldInfo &field, const std::string &wire) {
  if (activeValueSink)
    recordValueDiagnostic(node, field.x3dName, wire,
                          "not one of " + enumChoices(field) + "; the default is kept");
}

void noteLayoutEnumSyntax(const FieldInfo &field, const std::string &wire) {
  if (!activeValueSink) return;
  for (const auto &token : splitStringList(wire)) {
    if (std::ranges::find(field.enumTokens, std::string_view(token)) != field.enumTokens.end())
      continue;
    recordValueDiagnostic("Layout", field.x3dName, wire,
                          "'" + token + "' is not one of " + enumChoices(field));
    return;
  }
}

void noteValueSyntax(const std::string &node, const std::string &field,
                     X3DFieldType type, const std::string &wire) {
  if (!activeValueSink) return;
  if (type == X3DFieldType::MFString && isUnquotedMFString(wire))
    recordValueDiagnostic(node, field, wire, "not in double quotes; read as one string",
                          true);
  if (auto problem = checkValueSyntax(type, wire))
    recordValueDiagnostic(node, field, wire, std::move(*problem));
}

namespace {

// Check one token as checkValueSyntax does and decode it as parseValue does.
template <typename Number>
bool checkedNumber(std::string_view token, bool floatType, Number &out) {
  if constexpr (std::is_same_v<Number, int>) {
    if (const auto v = shortDecimal(token)) {
      out = *v;
      return true;
    }
    if (!isIntToken(trimSpace(token))) return false;
    out = parseIntView(token);
  } else {
    // An ordinary number needs one conversion. Signs, spaces, limits and errors
    // take the full check.
    const char *const end = token.data() + token.size();
    Number plain{};
    if (const auto [ptr, ec] = fromChars(token.data(), end, plain);
        ec == std::errc{} && ptr == end &&
        std::fabs(plain) < std::numeric_limits<Number>::max()) {
      out = plain;
      return true;
    }
    double value = 0.0;
    if (!isFloatToken(trimSpace(token), &value) ||
        (floatType && std::fabs(value) >= kFloatOverflow))
      return false;
    out = parseReal<Number>(token);
  }
  return true;
}

// nullopt when checkValueSyntax would report anything; the caller then takes
// the general path, which records the diagnostic.
template <typename Tuple, typename Number, std::size_t Width>
std::optional<std::any> readCheckedTuples(X3DFieldType type, std::string_view s,
                                          std::size_t elements) {
  if (elements % Width != 0) return std::nullopt;
  const bool floatType = isFloatType(type);
  std::vector<Tuple> values;
  values.reserve(elements / Width);
  std::array<Number, Width> c{};
  std::size_t n = 0;
  FieldTokens tokens(s);
  for (auto token = tokens.next(); !token.empty(); token = tokens.next()) {
    if (!checkedNumber(token, floatType, c[n % Width])) return std::nullopt;
    if (++n % Width != 0) continue;
    if constexpr (Width == 1)
      values.push_back(c[0]);
    else
      values.push_back(std::apply([](auto... v) { return Tuple{v...}; }, c));
  }
  if (n % Width != 0) return std::nullopt;
  return std::any(std::move(values));
}

std::optional<std::any> readChecked(X3DFieldType type, const std::string &s) {
  using T = X3DFieldType;
  switch (type) {
  case T::MFInt32: case T::MFFloat: case T::MFDouble: case T::MFTime:
  case T::MFVec2f: case T::MFVec3f: case T::MFColor: case T::MFColorRGBA:
  case T::MFVec4f: case T::MFVec2d: case T::MFVec3d: case T::MFVec4d:
    break;
  default:
    return std::nullopt;
  }
  const std::size_t elements = fieldElements(type, s);
  if (parse_meter::active()) parse_meter::checkFieldElements(elements);
  switch (type) {
  case T::MFInt32: return readCheckedTuples<int, int, 1>(type, s, elements);
  case T::MFFloat: return readCheckedTuples<float, float, 1>(type, s, elements);
  case T::MFDouble:
  case T::MFTime: return readCheckedTuples<double, double, 1>(type, s, elements);
  case T::MFVec2f: return readCheckedTuples<SFVec2f, float, 2>(type, s, elements);
  case T::MFVec3f: return readCheckedTuples<SFVec3f, float, 3>(type, s, elements);
  case T::MFColor: return readCheckedTuples<SFColor, float, 3>(type, s, elements);
  case T::MFColorRGBA: return readCheckedTuples<SFColorRGBA, float, 4>(type, s, elements);
  case T::MFVec4f: return readCheckedTuples<SFVec4f, float, 4>(type, s, elements);
  case T::MFVec2d: return readCheckedTuples<SFVec2d, double, 2>(type, s, elements);
  case T::MFVec3d: return readCheckedTuples<SFVec3d, double, 3>(type, s, elements);
  default: return readCheckedTuples<SFVec4d, double, 4>(type, s, elements);
  }
}

} // namespace

namespace {

// Whether parseValue can read every number of a single value from `s`. It
// takes the number a token starts with, so "5px" is 5 but "big" is nothing.
bool readsWholeValue(X3DFieldType type, std::string_view s) {
  const Shape shape = shapeOf(type);
  if (shape.width == 0 || shape.multiple) return true;
  FieldTokens tokens(s);
  for (std::size_t n = 0; n < shape.width; ++n) {
    const std::string_view t = trimSpace(tokens.next());
    if (t.empty()) return false;
    if (shape.kind == TokenKind::Bool) {
      if (!isWord(t, "true") && !isWord(t, "false") && t != "1" && t != "0") return false;
      continue;
    }
    if (shape.kind == TokenKind::Int) {
      if (!leadingInt(t)) return false;
      continue;
    }
    const std::string_view number = t.front() == '+' ? t.substr(1) : t;
    double value = 0.0;
    if (number.starts_with("+") || (number.size() != t.size() && number.starts_with("-")) ||
        fromChars(number.data(), number.data() + number.size(), value).ec != std::errc{} ||
        !std::isfinite(value) || (isFloatType(type) && std::fabs(value) >= kFloatOverflow))
      return false;
  }
  return true;
}

} // namespace

std::any parseCheckedValue(const std::string &node, const std::string &field,
                           X3DFieldType type, const std::string &wire, std::string_view otherwise) {
  const Shape shape = shapeOf(type);
  if (shape.width == 0 || shape.multiple) {
    if (auto value = readChecked(type, wire)) return std::move(*value);
    noteValueSyntax(node, field, type, wire);
    return parseValue(type, wire);
  }
  if (parse_meter::active()) parse_meter::checkFieldElements(fieldElements(type, wire));
  auto problem = checkValueSyntax(type, wire);
  if (!problem) return parseValue(type, wire);
  const bool whole = readsWholeValue(type, wire);
  if (!whole) {
    *problem += "; ";
    *problem += otherwise;
    if (field == "scale" && type == X3DFieldType::SFVec3f) {
      FieldTokens tokens(wire);
      const std::string factor(tokens.next());
      if (isFloatToken(factor) && tokens.next().empty())
        *problem += " (a uniform scale is \"" + factor + " " + factor + " " + factor + "\")";
    }
  } else if (type == X3DFieldType::SFBool) {
    *problem += std::string("; read as ") + (std::any_cast<SFBool>(parseValue(type, wire)) ? "true" : "false");
  }
  recordValueDiagnostic(node, field, wire, std::move(*problem));
  return whole ? parseValue(type, wire) : std::any{};
}

MFInt32 parsePixelTexture3DImage(const std::string &wire) {
  MFInt32 image;
  const auto tokens = tokenize(wire);
  image.reserve(tokens.size());
  bool reported = false;
  for (const auto &token : tokens) {
    std::string_view digits(token);
    const bool negative = digits.starts_with("-");
    if (negative || digits.starts_with("+")) digits.remove_prefix(1);
    const bool hex = digits.starts_with("0x") || digits.starts_with("0X");
    if (hex) digits.remove_prefix(2);
    std::uint32_t magnitude = 0;
    const auto end = digits.data() + digits.size();
    const auto [parsed, error] = std::from_chars(digits.data(), end, magnitude,
                                                hex ? 16 : 10);
    const std::int64_t value = negative ? -static_cast<std::int64_t>(magnitude)
                                        : magnitude;
    const bool header = image.size() < 4;
    if (error != std::errc{} || parsed != end ||
        value < std::numeric_limits<std::int32_t>::min() ||
        (header && value > std::numeric_limits<std::int32_t>::max())) {
      if (!reported) {
        recordValueDiagnostic("PixelTexture3D", "image", wire,
                              "'" + token + (header ? "' is not a signed 32-bit header value"
                                                     : "' is not a packed 32-bit texel"));
        reported = true;
      }
      image.push_back(0);
    } else {
      image.push_back(static_cast<std::int32_t>(value));
    }
  }
  return image;
}

namespace {

using x3d::runtime::FieldValue;

FieldValueParse fail(std::string why) { return {std::nullopt, std::move(why)}; }

std::string componentWord(std::size_t index, std::size_t width) {
  return width > 1 ? "component " + std::to_string(index % width + 1) + " of value " +
                         std::to_string(index / width + 1)
                   : "value " + std::to_string(index + 1);
}

// Numeric and boolean types: token syntax, range and arity.
std::optional<std::string> strictTokens(X3DFieldType type, std::string_view wire) {
  const Shape shape = shapeOf(type);
  FieldTokens tokens(wire);
  std::size_t n = 0;
  for (auto token = tokens.next(); !token.empty(); token = tokens.next(), ++n) {
    const std::string_view t = trimSpace(token);
    const bool ok = shape.kind == TokenKind::Int    ? isIntToken(t)
                    : shape.kind == TokenKind::Bool ? isBoolToken(t)
                                                    : isFloatToken(t);
    if (!ok)
      return componentWord(n, shape.width) + ": '" + std::string(t) + "' is not " +
             kindName(shape.kind);
    if (shape.kind == TokenKind::Int) {
      const long long v = std::strtoll(std::string(t).c_str(), nullptr, 0);
      if (v > std::numeric_limits<int>::max() || v < std::numeric_limits<int>::min())
        return componentWord(n, shape.width) + ": '" + std::string(t) + "' is outside SFInt32";
    }
    if (isFloatType(type) &&
        std::fabs(parseReal<double>(t)) >= kFloatOverflow)
      return componentWord(n, shape.width) + ": '" + std::string(t) + "' is outside float range";
  }
  if (!shape.multiple && n < shape.width)
    return componentWord(n, shape.width) + " is missing (expected " + std::to_string(shape.width) +
           ", got " + std::to_string(n) + ")";
  if (!shape.multiple && n > shape.width)
    return "expected " + std::to_string(shape.width) + (shape.width == 1 ? " value" : " values") +
           ", got " + std::to_string(n);
  if (shape.multiple && n % shape.width != 0)
    return componentWord(n, shape.width) + " is missing (" + std::to_string(n) +
           " numbers is not a multiple of " + std::to_string(shape.width) + ")";
  return std::nullopt;
}

// Double-quoted strings, optionally inside one pair of brackets.
std::optional<std::vector<std::string>> strictStrings(std::string_view s, std::string &error) {
  std::vector<std::string> out;
  std::size_t i = 0, end = s.size();
  auto skip = [&] {
    while (i < end && (std::isspace(static_cast<unsigned char>(s[i])) || s[i] == ',')) ++i;
  };
  skip();
  if (i < end && s[i] == '[') {
    std::size_t close = s.find_last_not_of(" \t\r\n");
    if (close == std::string_view::npos || s[close] != ']') {
      error = "'[' without a closing ']'";
      return std::nullopt;
    }
    ++i;
    end = close;
  }
  for (skip(); i < end; skip()) {
    if (s[i] != '"') {
      error = "string " + std::to_string(out.size() + 1) + " is not double-quoted";
      return std::nullopt;
    }
    std::string value;
    bool closed = false;
    for (++i; i < end; ++i) {
      if (s[i] == '\\') {
        if (i + 1 >= end || (s[i + 1] != '"' && s[i + 1] != '\\')) {
          error = "string " + std::to_string(out.size() + 1) + ": only \\\" and \\\\ escapes are allowed";
          return std::nullopt;
        }
        value += s[++i];
      } else if (s[i] == '"') {
        closed = true;
        ++i;
        break;
      } else {
        value += s[i];
      }
    }
    if (!closed) {
      error = "string " + std::to_string(out.size() + 1) + " has no closing quote";
      return std::nullopt;
    }
    out.push_back(std::move(value));
  }
  return out;
}

// SFImage values from `tokens` starting at `i`; advances `i`.
std::optional<SFImage> strictImage(const std::vector<std::string> &tokens, std::size_t &i,
                                   std::size_t ordinal, std::string &error) {
  const std::string which = "image " + std::to_string(ordinal);
  auto header = [&](const char *name, long long &out) {
    if (i >= tokens.size()) {
      error = which + ": " + name + " is missing";
      return false;
    }
    const std::string_view t = trimSpace(tokens[i]);
    if (!isIntToken(t) || (out = std::strtoll(std::string(t).c_str(), nullptr, 0)) < 0) {
      error = which + ": " + name + " '" + std::string(t) + "' is not a non-negative integer";
      return false;
    }
    ++i;
    return true;
  };
  long long w = 0, h = 0, c = 0;
  if (!header("width", w) || !header("height", h) || !header("numComponents", c)) return std::nullopt;
  if (c > 4) {
    error = which + ": numComponents " + std::to_string(c) + " is above 4";
    return std::nullopt;
  }
  const unsigned long long pixels = static_cast<unsigned long long>(w) * static_cast<unsigned long long>(h);
  if (pixels > 0 && c == 0) {
    error = which + ": a non-empty image needs 1 to 4 components";
    return std::nullopt;
  }
  if (pixels > tokens.size() - i) {
    error = which + ": pixel " + std::to_string(tokens.size() - i + 1) + " is missing (expected " +
            std::to_string(pixels) + ")";
    return std::nullopt;
  }
  const unsigned long long limit = c == 0 ? 0 : (1ull << (8 * c)) - 1;
  SFImage img{static_cast<int>(w), static_cast<int>(h), static_cast<int>(c), {}};
  img.data.reserve(pixels * c);
  for (unsigned long long p = 0; p < pixels; ++p, ++i) {
    const std::string_view t = trimSpace(tokens[i]);
    if (!isIntToken(t) || t.front() == '-') {
      error = which + ": pixel " + std::to_string(p + 1) + " '" + std::string(t) + "' is not a pixel value";
      return std::nullopt;
    }
    const unsigned long long v = parseImagePixel(std::string(t));
    if (v > limit) {
      error = which + ": pixel " + std::to_string(p + 1) + " needs more than " + std::to_string(c) +
              " bytes";
      return std::nullopt;
    }
    for (long long b = c - 1; b >= 0; --b) img.data.push_back(static_cast<unsigned char>(v >> (8 * b)));
  }
  return img;
}

} // namespace

FieldValueParse parseFieldValue(X3DFieldType type, std::string_view text) {
  using T = X3DFieldType;
  const std::string s(text);
  switch (type) {
  case T::SFNode: case T::MFNode:
    return fail("node fields have no text form");
  case T::SFString:
    return {FieldValue::of(type, s), {}};
  case T::MFString: {
    std::string error;
    auto strings = strictStrings(text, error);
    if (!strings) return fail(error);
    return {FieldValue::of(type, std::move(*strings)), {}};
  }
  case T::SFEnum: case T::MFEnum: {
    auto tokens = tokenize(s);
    for (std::size_t i = 0; i < tokens.size(); ++i) {
      // The XML attribute form may double-quote each token, as the readers accept.
      std::string &t = tokens[i];
      if (t.size() >= 2 && t.front() == '"' && t.back() == '"') t = t.substr(1, t.size() - 2);
      if (t.empty() || t.find_first_of("\"'") != std::string::npos)
        return fail("token " + std::to_string(i + 1) + " '" + tokens[i] +
                    "' is not a bare or double-quoted token");
    }
    if (type == T::SFEnum) {
      if (tokens.size() != 1)
        return fail("expected 1 token, got " + std::to_string(tokens.size()));
      return {FieldValue::of(type, tokens.front()), {}};
    }
    return {FieldValue::of(type, std::move(tokens)), {}};
  }
  case T::SFImage: case T::MFImage: {
    const auto tokens = tokenize(s);
    std::vector<SFImage> images;
    std::string error;
    std::size_t i = 0;
    if (type == T::MFImage && tokens.empty()) // an empty MFImage holds no images
      return {FieldValue::of(type, std::move(images)), {}};
    do {
      auto img = strictImage(tokens, i, images.size() + 1, error);
      if (!img) return fail(error);
      images.push_back(std::move(*img));
    } while (type == T::MFImage && i < tokens.size());
    if (i < tokens.size())
      return fail(std::to_string(tokens.size() - i) + " extra numbers after the image");
    if (type == T::SFImage) return {FieldValue::of(type, std::move(images.front())), {}};
    return {FieldValue::of(type, std::move(images)), {}};
  }
  default: break;
  }
  if (auto why = strictTokens(type, s)) return fail(*why);
  auto value = FieldValue::fromAny(type, parseValue(type, s));
  if (!value) return fail("unsupported field type");
  return {std::move(value), {}};
}

std::string formatFieldValue(const x3d::runtime::FieldValue &value) {
  using T = X3DFieldType;
  switch (value.type()) {
  case T::SFNode: case T::MFNode: return {};
  case T::SFEnum: return *value.get<std::string>();
  case T::MFEnum: {
    std::string out;
    for (const auto &t : *value.get<std::vector<std::string>>()) {
      if (!out.empty()) out += ' ';
      out += t;
    }
    return out;
  }
  default: return formatValue(value.type(), value.toAny());
  }
}

} // namespace x3d::codec
