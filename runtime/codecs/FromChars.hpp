// FromChars.hpp — std::from_chars for float and double on every supported
// standard library. libc++ has those overloads from LLVM 20, and Apple's
// system libc++ from macOS 26; a build for an older one converts with strtod.
#ifndef X3D_CODECS_FROM_CHARS_HPP
#define X3D_CODECS_FROM_CHARS_HPP

#include <charconv>
#include <type_traits>

#if defined(_LIBCPP_VERSION) && \
    (!defined(_LIBCPP_AVAILABILITY_HAS_FROM_CHARS_FLOATING_POINT) || \
     !_LIBCPP_AVAILABILITY_HAS_FROM_CHARS_FLOATING_POINT)
#define X3D_FROM_CHARS_USES_STRTOD 1
#else
#define X3D_FROM_CHARS_USES_STRTOD 0
#endif

namespace x3d::codec {
namespace detail {

/// std::from_chars(first, last, value) for a decimal number, through
/// std::strtof or std::strtod. The C locale's decimal point does not matter.
std::from_chars_result fromCharsStrtod(const char *first, const char *last, float &value) noexcept;
std::from_chars_result fromCharsStrtod(const char *first, const char *last, double &value) noexcept;

} // namespace detail

/// std::from_chars(first, last, value): no leading space or '+', and `value`
/// keeps its content on an error.
template <class Number>
std::from_chars_result fromChars(const char *first, const char *last, Number &value) noexcept {
#if X3D_FROM_CHARS_USES_STRTOD
  if constexpr (std::is_floating_point_v<Number>)
    return detail::fromCharsStrtod(first, last, value);
  else
#endif
    return std::from_chars(first, last, value);
}

} // namespace x3d::codec

#endif // X3D_CODECS_FROM_CHARS_HPP
