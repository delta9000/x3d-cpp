// The strtod path of codec::fromChars, which only builds for an older libc++
// take at run time, against the contract and results of std::from_chars.
#include "FromChars.hpp"

#include "doctest/doctest.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <system_error>

namespace from_chars_checks {

struct Read {
  double value = 42;
  std::ptrdiff_t used = 0;
  std::errc error{};
};

template <class Number = double> Read viaStrtod(const std::string &text) {
  Number value = 42;
  const char *begin = text.data();
  const auto r = x3d::codec::detail::fromCharsStrtod(begin, begin + text.size(), value);
  return {static_cast<double>(value), r.ptr - begin, r.ec};
}

#if !X3D_FROM_CHARS_USES_STRTOD
template <class Number> void compare(const std::string &text) {
  Number expected = 42, actual = 42;
  const char *begin = text.data(), *end = begin + text.size();
  const auto e = std::from_chars(begin, end, expected);
  const auto a = x3d::codec::detail::fromCharsStrtod(begin, end, actual);
  INFO("text: ", text);
  CHECK(a.ec == e.ec);
  CHECK(a.ptr == e.ptr);
  CHECK(std::isnan(actual) == std::isnan(expected));
  if (!std::isnan(expected) && e.ec == std::errc{}) {
    CHECK(actual == expected);
    CHECK(std::signbit(actual) == std::signbit(expected));
  }
}
#endif

} // namespace from_chars_checks

TEST_CASE("from_chars: the strtod path keeps the std::from_chars contract") {
  using namespace from_chars_checks;
  CHECK(viaStrtod("1.5").value == 1.5);
  CHECK(viaStrtod("-.25e1,").value == -2.5);
  CHECK(viaStrtod("-.25e1,").used == 6);
  CHECK(viaStrtod("3,5").used == 1);
  CHECK(viaStrtod("0x10").used == 1);
  CHECK(viaStrtod("7e+").used == 1);
  CHECK(std::signbit(viaStrtod("-0.000").value));
  for (const char *bad : {"", "-", ".", "+1", " 1", "e5", "--1", "-.", "in", "x"}) {
    const auto r = viaStrtod(bad);
    INFO("text: ", bad);
    CHECK(r.error == std::errc::invalid_argument);
    CHECK(r.used == 0);
    CHECK(r.value == 42);
  }
  for (const char *outside : {"1e400", "-1e400", "1e-400", "1e99999999999999999999", "0.1e-99999999999999999999"}) {
    const auto r = viaStrtod(outside);
    INFO("text: ", outside);
    CHECK(r.error == std::errc::result_out_of_range);
    CHECK(r.value == 42);
  }
  CHECK(viaStrtod<float>("1e39").error == std::errc::result_out_of_range);
  CHECK(viaStrtod<float>("16777217").value == 16777216.0);
  CHECK(viaStrtod("inf").value == std::numeric_limits<double>::infinity());
}

TEST_CASE("from_chars: the strtod path reads very long numbers exactly") {
  using namespace from_chars_checks;
  const std::string zeros(5000, '0');
  CHECK(viaStrtod("1" + zeros + "e-5000").value == 1.0);
  CHECK(viaStrtod("0." + zeros + "1e5001").value == 1.0);
  // Halfway between 1 and the next double, then the same with a last digit
  // far past the ones kept.
  const std::string tie = "1.00000000000000011102230246251565404236316680908203125";
  CHECK(viaStrtod(tie).value == 1.0);
  CHECK(viaStrtod(tie + zeros + "1").value == std::nextafter(1.0, 2.0));
  CHECK(viaStrtod(tie + zeros).value == 1.0);
}

#if !X3D_FROM_CHARS_USES_STRTOD
TEST_CASE("from_chars: the strtod path agrees with the standard library") {
  using namespace from_chars_checks;
  for (const char *text : {"infinity", "-INF", "nan", "nan(ab_1)", "nan(", "nan(-)", "infinit", "1.e3", "1..2",
                           "1e5e5", "00012.50", "4.9406564584124654e-324", "2.2250738585072011e-308",
                           "1.7976931348623157e308", "1.7976931348623159e308", "3.4028235e38", "3.4028236e38",
                           "1.4e-45", "0e999", "-0"}) {
    compare<double>(text);
    compare<float>(text);
  }
  std::mt19937_64 random(20261223);
  const std::string alphabet = "0123456789012345678901234567890123456789..eE+-";
  for (int i = 0; i < 20000; ++i) {
    std::string text;
    for (auto n = random() % 24; n > 0; --n) text += alphabet[random() % alphabet.size()];
    compare<double>(text);
    compare<float>(text);
    const std::uint64_t bits = random();
    double number;
    std::memcpy(&number, &bits, sizeof number);
    if (!std::isfinite(number)) continue;
    char printed[64];
    const auto done = std::to_chars(printed, printed + sizeof printed, number);
    compare<double>(std::string(printed, done.ptr));
    compare<float>(std::string(printed, done.ptr));
  }
}
#endif
