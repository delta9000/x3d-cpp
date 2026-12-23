#include "FromChars.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <system_error>

namespace x3d::codec::detail {
namespace {

// A tie between two doubles has at most 767 significant digits. Past that a
// single 1 stands for any non-zero rest, so a long number costs linear time.
// Microsoft's strtod ignores digits after the 768th, so the 1 must be there.
constexpr std::size_t kMaxDigits = 767;

bool isDigit(char c) { return c >= '0' && c <= '9'; }

const char *skipWord(const char *p, const char *last, std::string_view lower) {
  for (const char c : lower) {
    if (p == last || (*p | 0x20) != c) return nullptr;
    ++p;
  }
  return p;
}

template <class Number>
std::from_chars_result nonFinite(const char *first, const char *p, const char *last, bool negative,
                                 Number &value) {
  Number result = std::numeric_limits<Number>::infinity();
  const char *end = skipWord(p, last, "infinity");
  if (!end) end = skipWord(p, last, "inf");
  if (!end) {
    end = skipWord(p, last, "nan");
    if (!end) return {first, std::errc::invalid_argument};
    result = std::numeric_limits<Number>::quiet_NaN();
    if (end != last && *end == '(') {
      const char *q = end + 1;
      while (q != last && (isDigit(*q) || *q == '_' || ((*q | 0x20) >= 'a' && (*q | 0x20) <= 'z'))) ++q;
      if (q != last && *q == ')') end = q + 1;
    }
  }
  value = negative ? -result : result;
  return {end, std::errc{}};
}

// Rewrites the number as digits and an exponent, which strtod reads the same
// way in every locale.
template <class Number, class Convert>
std::from_chars_result convert(const char *first, const char *last, Number &value, Convert strto) {
  const char *p = first;
  const bool negative = p != last && *p == '-';
  if (negative) ++p;

  std::array<char, kMaxDigits + 32> text; // sign, digits, rest, exponent
  char *out = text.data();
  if (negative) *out++ = '-';
  char *const digits = out;
  bool any = false, point = false, rest = false;
  long long scale = 0;
  for (; p != last; ++p) {
    if (*p == '.' && !point) {
      point = true;
      continue;
    }
    if (!isDigit(*p)) break;
    any = true;
    if (out == digits && *p == '0') { // leading zero
      if (point) --scale;
    } else if (static_cast<std::size_t>(out - digits) < kMaxDigits) {
      *out++ = *p;
      if (point) --scale;
    } else {
      rest = rest || *p != '0';
      if (!point) ++scale;
    }
  }
  if (!any) {
    if (point) return {first, std::errc::invalid_argument};
    return nonFinite(first, p, last, negative, value);
  }
  if (p != last && (*p == 'e' || *p == 'E')) {
    const char *q = p + 1;
    const bool minus = q != last && *q == '-';
    if (q != last && (*q == '-' || *q == '+')) ++q;
    if (q != last && isDigit(*q)) {
      constexpr long long kSaturated = 1'000'000'000'000'000'000;
      long long exponent = 0;
      for (; q != last && isDigit(*q); ++q)
        exponent = std::min(exponent * 10 + (*q - '0'), kSaturated / 10);
      scale += minus ? -exponent : exponent;
      p = q;
    }
  }
  if (out == digits) {
    value = negative ? -Number{0} : Number{0};
    return {p, std::errc{}};
  }
  if (rest) {
    *out++ = '1';
    --scale;
  }
  *out++ = 'e';
  // Far outside the range of double with any number of digits kept above.
  scale = std::clamp(scale, -100'000LL, 100'000LL);
  out = std::to_chars(out, text.data() + text.size() - 1, scale).ptr;
  *out = '\0';
  const Number result = strto(text.data());
  if (result == 0 || std::isinf(result)) return {p, std::errc::result_out_of_range};
  value = result;
  return {p, std::errc{}};
}

} // namespace

std::from_chars_result fromCharsStrtod(const char *first, const char *last, float &value) noexcept {
  return convert(first, last, value, [](const char *s) { return std::strtof(s, nullptr); });
}

std::from_chars_result fromCharsStrtod(const char *first, const char *last, double &value) noexcept {
  return convert(first, last, value, [](const char *s) { return std::strtod(s, nullptr); });
}

} // namespace x3d::codec::detail
