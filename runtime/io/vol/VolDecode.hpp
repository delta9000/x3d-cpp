// Paul Bourke's volumetric data format (".vol"), the [VOL] reference that
// ISO/IEC 19775-1 §33.4.2 recommends for ImageTexture3D.
//
// A five-line ASCII header, each line ending in a linefeed, followed by raw
// cells:
//   1. a comment;
//   2. the grid size, three positive integers x y z;
//   3. the cell size, three positive numbers;
//   4. the world position of the lower corner, three numbers;
//   5. the data type and the byte order: 1, 2, 4 or 8 bits per unsigned cell,
//      16 for a signed short, 32 for a signed int; 0 for big endian, 1 for
//      little endian.
// Cells run x fastest, then y, then z. The format has no magic number, so a
// file is one only when its whole header parses and its data is long enough.
// Cells narrower than a byte are packed most significant bit first, without
// row padding. The cell size and corner place the grid in world space, which a
// texture does not use.
//
// The result is an RGBA8 intensity volume, texel (0,0,0) at texture
// coordinate (0,0,0): 1-, 2- and 4-bit levels spread evenly over 0..255,
// bytes are copied, and 16- and 32-bit cells map linearly from the volume's
// range to 0..255.
#ifndef X3D_RUNTIME_IO_VOL_VOL_DECODE_HPP
#define X3D_RUNTIME_IO_VOL_VOL_DECODE_HPP

#include "TextureResolver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime::io::vol {

namespace detail {

struct Header {
  std::uint64_t x = 0, y = 0, z = 0;
  int bits = 0;
  bool bigEndian = false;
  std::size_t dataOffset = 0;
  std::uint64_t dataBytes = 0;
};

constexpr std::size_t kMaxLine = 4096;
constexpr std::uint64_t kMaxSide = 4096, kMaxTexels = std::uint64_t(1) << 28;

/// Parse the header; nullopt unless every line and the data length check out.
inline std::optional<Header> parse(const std::uint8_t *b, std::size_t n) {
  const std::string_view all(reinterpret_cast<const char *>(b), n);
  std::string_view lines[5];
  std::size_t pos = 0;
  for (auto &line : lines) {
    const std::size_t eol = all.find('\n', pos);
    if (eol == std::string_view::npos || eol - pos > kMaxLine) return std::nullopt;
    line = all.substr(pos, eol - pos);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    pos = eol + 1;
  }
  // The comment is text: no control bytes but tab.
  for (char c : lines[0])
    if (static_cast<unsigned char>(c) < 0x20 && c != '\t') return std::nullopt;

  // Exactly `count` numbers on a line, and nothing else.
  const auto numbers = [](std::string_view line, int count, double *out) {
    std::istringstream in{std::string(line)};
    for (int i = 0; i < count; ++i)
      if (!(in >> out[i]) || !std::isfinite(out[i])) return false;
    std::string rest;
    return !(in >> rest);
  };
  const auto integral = [](double v) { return v == std::floor(v); };
  double size[3], cell[3], corner[3], type[2];
  if (!numbers(lines[1], 3, size) || !numbers(lines[2], 3, cell) ||
      !numbers(lines[3], 3, corner) || !numbers(lines[4], 2, type))
    return std::nullopt;
  for (int i = 0; i < 3; ++i) {
    if (!integral(size[i]) || size[i] < 1 || size[i] > double(kMaxSide)) return std::nullopt;
    if (!(cell[i] > 0)) return std::nullopt;
  }
  if (!integral(type[0]) || type[0] < 1 || type[0] > 32 || !integral(type[1]) ||
      (type[1] != 0 && type[1] != 1))
    return std::nullopt;
  const int bits = static_cast<int>(type[0]);
  if (bits != 1 && bits != 2 && bits != 4 && bits != 8 && bits != 16 && bits != 32)
    return std::nullopt;

  Header h;
  h.x = static_cast<std::uint64_t>(size[0]);
  h.y = static_cast<std::uint64_t>(size[1]);
  h.z = static_cast<std::uint64_t>(size[2]);
  if (h.x * h.y * h.z > kMaxTexels) return std::nullopt;
  h.bits = bits;
  h.bigEndian = type[1] == 0;
  h.dataOffset = pos;
  h.dataBytes = (h.x * h.y * h.z * std::uint64_t(bits) + 7) / 8;
  if (n - pos < h.dataBytes) return std::nullopt;
  return h;
}

} // namespace detail

/// True when the bytes hold a whole .vol header and enough cell data.
inline bool isVol(const std::uint8_t *b, std::size_t n) {
  return detail::parse(b, n).has_value();
}

/// Decode .vol bytes into an RGBA8 volume (TexturePixels::depth slices);
/// nullopt when the header or data does not check out.
inline std::optional<x3d::runtime::extract::TexturePixels>
decodeVol(const std::uint8_t *bytes, std::size_t n) {
  const auto header = detail::parse(bytes, n);
  if (!header) return std::nullopt;
  const detail::Header &h = *header;
  const std::uint64_t count = h.x * h.y * h.z;
  const std::uint8_t *data = bytes + h.dataOffset;

  const auto cell = [&](std::uint64_t i) -> double {
    switch (h.bits) {
    case 1: case 2: case 4: {
      const std::uint64_t bit = i * h.bits;
      const unsigned shift = 8 - h.bits - static_cast<unsigned>(bit % 8);
      return (data[bit / 8] >> shift) & ((1u << h.bits) - 1);
    }
    case 8: return data[i];
    case 16: {
      const std::uint8_t *p = data + 2 * i;
      const auto v = static_cast<std::uint16_t>(h.bigEndian ? p[0] << 8 | p[1] : p[1] << 8 | p[0]);
      return static_cast<std::int16_t>(v);
    }
    default: {
      const std::uint8_t *p = data + 4 * i;
      std::uint32_t v = 0;
      for (int k = 0; k < 4; ++k) v |= std::uint32_t(p[h.bigEndian ? k : 3 - k]) << (8 * (3 - k));
      return static_cast<std::int32_t>(v);
    }
    }
  };

  double lo = 0.0, hi = 255.0;
  if (h.bits < 8) {
    hi = double((1u << h.bits) - 1);
  } else if (h.bits > 8) {
    lo = std::numeric_limits<double>::max();
    hi = std::numeric_limits<double>::lowest();
    for (std::uint64_t i = 0; i < count; ++i) {
      lo = std::min(lo, cell(i));
      hi = std::max(hi, cell(i));
    }
  }
  const double span = hi > lo ? hi - lo : 1.0;

  x3d::runtime::extract::TexturePixels out;
  out.width = static_cast<std::uint32_t>(h.x);
  out.height = static_cast<std::uint32_t>(h.y);
  out.depth = static_cast<std::uint32_t>(h.z);
  out.components = 1;
  out.rgba.resize(static_cast<std::size_t>(count) * 4);
  for (std::uint64_t i = 0; i < count; ++i) {
    const auto g = static_cast<std::uint8_t>(
        std::clamp((cell(i) - lo) / span * 255.0 + 0.5, 0.0, 255.0));
    std::uint8_t *px = out.rgba.data() + i * 4;
    px[0] = px[1] = px[2] = g;
    px[3] = 255;
  }
  return out;
}

} // namespace x3d::runtime::io::vol

#endif // X3D_RUNTIME_IO_VOL_VOL_DECODE_HPP
