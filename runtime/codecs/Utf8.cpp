#include "Utf8.hpp"

#include <cstring>

namespace x3d::codec::utf8 {

std::size_t sequenceLength(std::string_view s, std::size_t i) {
  const auto at = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
  const unsigned char b0 = at(i);
  if (b0 < 0x80) return 1;
  std::size_t len = 0;
  unsigned char lo = 0x80, hi = 0xBF; // allowed range of the second byte
  if (b0 >= 0xC2 && b0 <= 0xDF) {
    len = 2;
  } else if (b0 >= 0xE0 && b0 <= 0xEF) {
    len = 3;
    if (b0 == 0xE0) lo = 0xA0;      // no overlong forms
    else if (b0 == 0xED) hi = 0x9F; // no UTF-16 surrogates
  } else if (b0 >= 0xF0 && b0 <= 0xF4) {
    len = 4;
    if (b0 == 0xF0) lo = 0x90;      // no overlong forms
    else if (b0 == 0xF4) hi = 0x8F; // nothing above U+10FFFF
  } else {
    return 0;
  }
  if (s.size() - i < len) return 0;
  if (at(i + 1) < lo || at(i + 1) > hi) return 0;
  for (std::size_t k = 2; k < len; ++k)
    if (at(i + k) < 0x80 || at(i + k) > 0xBF) return 0;
  return len;
}

std::vector<std::uint32_t> codepoints(std::string_view s) {
  std::vector<std::uint32_t> decoded;
  constexpr unsigned leadMask[] = {0, 0x7F, 0x1F, 0x0F, 0x07};
  for (std::size_t i = 0; i < s.size();) {
    const auto len = sequenceLength(s, i);
    if (len == 0) {
      decoded.push_back(0xFFFD);
      ++i;
      continue;
    }
    std::uint32_t scalar = static_cast<unsigned char>(s[i]) & leadMask[len];
    for (std::size_t k = 1; k < len; ++k)
      scalar = (scalar << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    decoded.push_back(scalar);
    i += len;
  }
  return decoded;
}

std::size_t codepointCount(std::string_view s) {
  std::size_t count = 0;
  for (std::size_t i = 0; i < s.size(); ++count) {
    const auto len = sequenceLength(s, i);
    i += len == 0 ? 1 : len;
  }
  return count;
}

std::size_t firstInvalid(std::string_view s) {
  for (std::size_t i = 0; i < s.size();) {
    // Skip ASCII eight bytes at a time; any high bit falls through to the check.
    while (s.size() - i >= 8) {
      std::uint64_t word;
      std::memcpy(&word, s.data() + i, sizeof word);
      if (word & 0x8080808080808080u) break;
      i += 8;
    }
    if (i == s.size()) break;
    const std::size_t len = sequenceLength(s, i);
    if (len == 0) return i;
    i += len;
  }
  return std::string_view::npos;
}

std::string sanitize(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size();) {
    const std::size_t len = sequenceLength(s, i);
    if (len == 0) {
      out += kReplacement;
      ++i;
    } else {
      out.append(s, i, len);
      i += len;
    }
  }
  return out;
}

} // namespace x3d::codec::utf8
