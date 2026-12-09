// Utf8.hpp — UTF-8 well-formedness (RFC 3629) for codecs and glyph layout.
// Strings from a reader or the API may hold malformed bytes; the JSON, XML and
// glTF escapers write U+FFFD for each malformed byte so their output is UTF-8.
#ifndef X3D_CODECS_UTF8_HPP
#define X3D_CODECS_UTF8_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::codec::utf8 {

/// U+FFFD REPLACEMENT CHARACTER, UTF-8 encoded.
inline constexpr std::string_view kReplacement = "\xEF\xBF\xBD";

/// Length of the well-formed sequence starting at `s[i]` (1 to 4), or 0 when
/// the byte there does not start one: a stray continuation byte, an overlong
/// form, a surrogate, a code point above U+10FFFF or a truncated sequence.
std::size_t sequenceLength(std::string_view s, std::size_t i);

/// Decode scalar values, replacing each malformed byte with U+FFFD.
std::vector<std::uint32_t> codepoints(std::string_view s);

/// Count scalar values with the same malformed-byte fallback as codepoints().
std::size_t codepointCount(std::string_view s);

/// Offset of the first byte not in a well-formed sequence, or npos.
std::size_t firstInvalid(std::string_view s);

/// `s` with each malformed byte replaced by U+FFFD.
std::string sanitize(std::string_view s);

} // namespace x3d::codec::utf8

#endif // X3D_CODECS_UTF8_HPP
