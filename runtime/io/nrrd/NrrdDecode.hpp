// NRRD (Nearly Raw Raster Data, teem) volume decoding for ImageTexture3D
// (ISO/IEC 19775-1 §33.4.2 recommends NRRD among the 3D texture formats).
//
// Supported: attached headers ("NRRD000x" magic followed by the data), 2 to 4
// dimensions (a leading axis of 1 to 4 samples is the channel axis when the
// file has 4 dimensions, or when its kind names a colour or vector), every
// scalar type, raw / gzip / ascii / hex encodings, either endianness, and
// "byte skip" / "line skip" on the data. Detached headers ("data file") and
// bzip2 are not supported.
//
// The result is an RGBA8 volume: `width` x `height` x `depth` texels with x
// fastest, then y, then z, and texel (0,0,0) at texture coordinate (0,0,0).
// 8-bit unsigned samples are copied; any other type is mapped linearly from
// the volume's sample range to 0..255. One channel becomes intensity (L,L,L,1),
// two become intensity + alpha, three RGB, four RGBA.
#ifndef X3D_RUNTIME_IO_NRRD_NRRD_DECODE_HPP
#define X3D_RUNTIME_IO_NRRD_NRRD_DECODE_HPP

#include "Inflate.hpp"
#include "TextureResolver.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime::io::nrrd {

inline bool isNrrd(const std::uint8_t *b, std::size_t n) {
  return n >= 8 && std::memcmp(b, "NRRD000", 7) == 0 && b[7] >= '1' && b[7] <= '9';
}

namespace detail {

enum class Type { U8, S8, U16, S16, U32, S32, U64, S64, F32, F64 };

inline std::string lower(std::string s) {
  for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

inline std::string trim(std::string_view s) {
  std::size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return std::string(s.substr(a, b - a));
}

inline std::optional<Type> typeOf(const std::string &t) {
  static const struct {
    const char *name;
    Type type;
  } kTypes[] = {
      {"uchar", Type::U8},        {"unsigned char", Type::U8}, {"uint8", Type::U8},
      {"uint8_t", Type::U8},      {"signed char", Type::S8},   {"int8", Type::S8},
      {"int8_t", Type::S8},       {"short", Type::S16},        {"short int", Type::S16},
      {"signed short", Type::S16}, {"signed short int", Type::S16}, {"int16", Type::S16},
      {"int16_t", Type::S16},     {"ushort", Type::U16},       {"unsigned short", Type::U16},
      {"unsigned short int", Type::U16}, {"uint16", Type::U16}, {"uint16_t", Type::U16},
      {"int", Type::S32},         {"signed int", Type::S32},   {"int32", Type::S32},
      {"int32_t", Type::S32},     {"uint", Type::U32},         {"unsigned int", Type::U32},
      {"uint32", Type::U32},      {"uint32_t", Type::U32},     {"longlong", Type::S64},
      {"long long", Type::S64},   {"long long int", Type::S64}, {"signed long long", Type::S64},
      {"signed long long int", Type::S64}, {"int64", Type::S64}, {"int64_t", Type::S64},
      {"ulonglong", Type::U64},   {"unsigned long long", Type::U64},
      {"unsigned long long int", Type::U64}, {"uint64", Type::U64}, {"uint64_t", Type::U64},
      {"float", Type::F32},       {"double", Type::F64},
  };
  for (const auto &e : kTypes)
    if (t == e.name) return e.type;
  return std::nullopt;
}

inline std::size_t sizeOf(Type t) {
  switch (t) {
  case Type::U8: case Type::S8: return 1;
  case Type::U16: case Type::S16: return 2;
  case Type::U32: case Type::S32: case Type::F32: return 4;
  case Type::U64: case Type::S64: case Type::F64: return 8;
  }
  return 1;
}

/// One sample of `type` at `p`, as a double.
inline double sampleAt(const std::uint8_t *p, Type type, bool bigEndian) {
  std::uint8_t b[8];
  const std::size_t n = sizeOf(type);
  for (std::size_t i = 0; i < n; ++i) b[i] = bigEndian ? p[n - 1 - i] : p[i];
  switch (type) {
  case Type::U8: return b[0];
  case Type::S8: return static_cast<std::int8_t>(b[0]);
  case Type::U16: { std::uint16_t v; std::memcpy(&v, b, 2); return v; }
  case Type::S16: { std::int16_t v; std::memcpy(&v, b, 2); return v; }
  case Type::U32: { std::uint32_t v; std::memcpy(&v, b, 4); return v; }
  case Type::S32: { std::int32_t v; std::memcpy(&v, b, 4); return v; }
  case Type::U64: { std::uint64_t v; std::memcpy(&v, b, 8); return static_cast<double>(v); }
  case Type::S64: { std::int64_t v; std::memcpy(&v, b, 8); return static_cast<double>(v); }
  case Type::F32: { float v; std::memcpy(&v, b, 4); return v; }
  case Type::F64: { double v; std::memcpy(&v, b, 8); return v; }
  }
  return 0.0;
}

inline bool isColourKind(const std::string &k) {
  return k == "rgb-color" || k == "rgba-color" || k == "hsv-color" || k == "xyz-color" ||
         k == "vector" || k == "2-vector" || k == "3-vector" || k == "4-vector" ||
         k == "3-color" || k == "4-color" || k == "list" || k == "point" ||
         k == "covariant-vector" || k == "normal" || k == "complex";
}

} // namespace detail

/// Decode NRRD bytes into an RGBA8 volume (TexturePixels::depth slices);
/// nullopt when the file is malformed or uses an unsupported feature.
inline std::optional<x3d::runtime::extract::TexturePixels>
decodeNrrd(const std::uint8_t *bytes, std::size_t n) {
  using detail::Type;
  using detail::isColourKind;
  using detail::lower;
  using detail::sampleAt;
  using detail::sizeOf;
  using detail::trim;
  using detail::typeOf;
  if (!isNrrd(bytes, n)) return std::nullopt;
  const std::string_view all(reinterpret_cast<const char *>(bytes), n);

  // Header: one "field: value" per line up to the first empty line.
  std::size_t pos = all.find('\n');
  if (pos == std::string_view::npos) return std::nullopt;
  ++pos;
  std::optional<Type> type;
  int dimension = 0;
  std::vector<std::uint64_t> sizes;
  std::vector<std::string> kinds;
  std::string encoding = "raw";
  bool bigEndian = false;
  long long byteSkip = 0;
  long long lineSkip = 0;
  bool headerDone = false;
  while (pos < all.size()) {
    std::size_t eol = all.find('\n', pos);
    if (eol == std::string_view::npos) eol = all.size();
    std::string_view line = all.substr(pos, eol - pos);
    pos = eol + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) {
      headerDone = true;
      break;
    }
    if (line[0] == '#') continue;
    if (line.find(":=") != std::string_view::npos) continue; // key/value pair
    const std::size_t colon = line.find(": ");
    if (colon == std::string_view::npos) return std::nullopt;
    const std::string field = lower(trim(line.substr(0, colon)));
    const std::string value = trim(line.substr(colon + 2));
    std::istringstream in(value);
    if (field == "type") {
      type = typeOf(lower(value));
      if (!type) return std::nullopt;
    } else if (field == "dimension") {
      in >> dimension;
    } else if (field == "sizes") {
      std::uint64_t s = 0;
      while (in >> s) sizes.push_back(s);
    } else if (field == "kinds") {
      std::string k;
      while (in >> k) kinds.push_back(lower(k));
    } else if (field == "encoding") {
      encoding = lower(value);
    } else if (field == "endian") {
      bigEndian = lower(value) == "big";
    } else if (field == "byte skip" || field == "byteskip") {
      in >> byteSkip;
    } else if (field == "line skip" || field == "lineskip") {
      in >> lineSkip;
    } else if (field == "data file" || field == "datafile") {
      return std::nullopt; // detached data: a second file the resolver cannot reach
    }
  }
  if (!headerDone || !type || dimension < 2 || dimension > 4 ||
      static_cast<int>(sizes.size()) != dimension)
    return std::nullopt;

  // The channel axis is the first one when the volume has four axes, or when
  // its kind names a colour/vector and it holds at most 4 samples.
  bool channelAxis = dimension == 4;
  if (!channelAxis && !kinds.empty() && sizes[0] <= 4 && isColourKind(kinds[0]))
    channelAxis = true;
  const std::uint64_t channels = channelAxis ? sizes[0] : 1;
  const std::size_t first = channelAxis ? 1 : 0;
  const int spatial = dimension - static_cast<int>(first);
  if (channels < 1 || channels > 4 || spatial < 2 || spatial > 3) return std::nullopt;
  const std::uint64_t w = sizes[first], h = sizes[first + 1];
  const std::uint64_t d = spatial == 3 ? sizes[first + 2] : 1;
  constexpr std::uint64_t kMaxSide = 4096, kMaxTexels = std::uint64_t(1) << 28;
  if (w == 0 || h == 0 || d == 0 || w > kMaxSide || h > kMaxSide || d > kMaxSide ||
      w * h * d > kMaxTexels)
    return std::nullopt;
  const std::uint64_t count = w * h * d * channels;

  // The data, after the line and byte skips.
  std::string_view data = all.substr(std::min(pos, all.size()));
  for (long long i = 0; i < lineSkip; ++i) {
    const std::size_t eol = data.find('\n');
    if (eol == std::string_view::npos) return std::nullopt;
    data.remove_prefix(eol + 1);
  }
  std::string inflated;
  std::vector<double> values; // ascii / hex land here
  const std::size_t stride = sizeOf(*type);
  if (encoding == "gzip" || encoding == "gz") {
    try {
      inflated = x3d::codec::inflateGzip(data);
    } catch (...) {
      return std::nullopt;
    }
    data = inflated;
  } else if (encoding == "ascii" || encoding == "text" || encoding == "txt") {
    std::istringstream in{std::string(data)};
    // Each value takes at least two characters ("0 "), so the text bounds the
    // reserve, not the header's sizes (up to 2^30 doubles from a tiny file).
    values.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(count, data.size() / 2 + 1)));
    double v = 0;
    while (values.size() < count && in >> v) values.push_back(v);
    if (values.size() < count) return std::nullopt;
  } else if (encoding == "hex") {
    std::string raw;
    int nibble = -1;
    for (char c : data) {
      int v = -1;
      if (c >= '0' && c <= '9') v = c - '0';
      else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
      if (v < 0) continue;
      if (nibble < 0) nibble = v;
      else {
        raw.push_back(static_cast<char>(nibble * 16 + v));
        nibble = -1;
      }
    }
    inflated = std::move(raw);
    data = inflated;
  } else if (encoding != "raw") {
    return std::nullopt; // bzip2 and anything else
  }
  if (values.empty()) {
    const std::uint64_t need = count * stride;
    // byte skip -1 means the data is the last `need` bytes.
    if (byteSkip == -1) {
      if (data.size() < need) return std::nullopt;
      data.remove_prefix(data.size() - need);
    } else {
      if (byteSkip < 0 || static_cast<std::uint64_t>(byteSkip) > data.size()) return std::nullopt;
      data.remove_prefix(static_cast<std::size_t>(byteSkip));
    }
    if (data.size() < need) return std::nullopt;
  }
  auto sample = [&](std::uint64_t i) {
    if (!values.empty()) return values[static_cast<std::size_t>(i)];
    return sampleAt(reinterpret_cast<const std::uint8_t *>(data.data()) + i * stride, *type,
                    bigEndian);
  };

  // Linear map to 0..255 unless the samples already are 8-bit unsigned.
  double lo = 0.0, hi = 255.0;
  if (*type != Type::U8) {
    lo = std::numeric_limits<double>::max();
    hi = std::numeric_limits<double>::lowest();
    for (std::uint64_t i = 0; i < count; ++i) {
      const double v = sample(i);
      if (!std::isfinite(v)) continue; // NaN/inf samples do not set the range
      lo = std::min(lo, v);
      hi = std::max(hi, v);
    }
  }
  const double span = hi > lo ? hi - lo : 1.0;
  auto to8 = [&](double v) {
    const double t = (v - lo) / span * 255.0 + 0.5;
    if (!(t > 0.0)) return std::uint8_t{0}; // also NaN: no defined cast
    return static_cast<std::uint8_t>(std::min(t, 255.0));
  };

  x3d::runtime::extract::TexturePixels out;
  out.width = static_cast<std::uint32_t>(w);
  out.height = static_cast<std::uint32_t>(h);
  out.depth = static_cast<std::uint32_t>(d);
  out.components = static_cast<std::uint32_t>(channels);
  out.rgba.resize(static_cast<std::size_t>(w * h * d) * 4);
  for (std::uint64_t t = 0; t < w * h * d; ++t) {
    std::uint8_t c[4] = {0, 0, 0, 255};
    for (std::uint64_t k = 0; k < channels; ++k) c[k] = to8(sample(t * channels + k));
    std::uint8_t *px = out.rgba.data() + t * 4;
    switch (channels) {
    case 1: px[0] = px[1] = px[2] = c[0]; px[3] = 255; break;
    case 2: px[0] = px[1] = px[2] = c[0]; px[3] = c[1]; break;
    case 3: px[0] = c[0]; px[1] = c[1]; px[2] = c[2]; px[3] = 255; break;
    default: std::copy_n(c, 4, px); break;
    }
  }
  return out;
}

} // namespace x3d::runtime::io::nrrd

#endif // X3D_RUNTIME_IO_NRRD_NRRD_DECODE_HPP
