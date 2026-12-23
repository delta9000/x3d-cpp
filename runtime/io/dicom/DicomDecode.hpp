// DICOM (PS3.10 Part 10 files) image and volume decoding for ImageTexture3D
// (ISO/IEC 19775-1 §33.4.2 recommends DICOM among the 3D texture formats).
//
// Supported: a Part 10 file (128-byte preamble, "DICM", file meta group) whose
// transfer syntax is Implicit VR Little Endian, Explicit VR Little Endian,
// Explicit VR Big Endian, Deflated Explicit VR Little Endian, or RLE Lossless;
// MONOCHROME1, MONOCHROME2, RGB and YBR_FULL pixels of 8, 16 or 32 bits
// allocated, signed or unsigned, colour-by-pixel or colour-by-plane. A
// multi-frame object is a volume, frame 0 the first slice; a single-frame
// object is one slice. JPEG, JPEG-LS and JPEG 2000 transfer syntaxes, palette
// colour and files without the "DICM" preamble fail.
//
// Monochrome samples are masked to BitsStored, scaled by RescaleSlope and
// RescaleIntercept, and mapped to 0..255 through the first WindowCenter /
// WindowWidth pair (the PS3.3 C.11.2.1.2 linear function) or, without one,
// linearly from the volume's range; MONOCHROME1 is inverted. Colour samples
// must be 8-bit. The result is an RGBA8 volume, x fastest, then y, then z,
// with the first stored row at the top (bottom-left origin, like 2D textures).
#ifndef X3D_RUNTIME_IO_DICOM_DICOM_DECODE_HPP
#define X3D_RUNTIME_IO_DICOM_DICOM_DECODE_HPP

#include "Inflate.hpp"
#include "TextureResolver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime::io::dicom {

inline bool isDicom(const std::uint8_t *b, std::size_t n) {
  return n >= 132 && std::memcmp(b + 128, "DICM", 4) == 0;
}

namespace detail {

constexpr std::uint32_t kUndefined = 0xFFFFFFFFu;
constexpr int kMaxNesting = 16;

constexpr std::uint32_t tag(std::uint16_t group, std::uint16_t element) {
  return (std::uint32_t(group) << 16) | element;
}

struct Element {
  std::uint32_t tag = 0;
  char vr[2] = {0, 0};
  std::uint32_t length = 0;
  std::size_t value = 0; // offset of the value
};

/// A cursor over one dataset encoding.
struct Reader {
  const std::uint8_t *data = nullptr;
  std::size_t size = 0;
  std::size_t pos = 0;
  bool explicitVr = true;
  bool bigEndian = false;

  bool has(std::size_t n) const { return n <= size && pos <= size - n; }

  std::uint16_t u16(std::size_t at) const {
    return bigEndian ? std::uint16_t(data[at] << 8 | data[at + 1])
                     : std::uint16_t(data[at] | data[at + 1] << 8);
  }
  std::uint32_t u32(std::size_t at) const {
    return bigEndian ? std::uint32_t(data[at]) << 24 | std::uint32_t(data[at + 1]) << 16 |
                           std::uint32_t(data[at + 2]) << 8 | data[at + 3]
                     : std::uint32_t(data[at]) | std::uint32_t(data[at + 1]) << 8 |
                           std::uint32_t(data[at + 2]) << 16 | std::uint32_t(data[at + 3]) << 24;
  }

  /// Read one element header; the value starts at `out.value`.
  bool header(Element &out) {
    if (!has(8)) return false;
    const std::uint16_t group = u16(pos), element = u16(pos + 2);
    out.tag = tag(group, element);
    // Item and delimiter tags always use the implicit form.
    if (group == 0xFFFE || !explicitVr) {
      out.vr[0] = out.vr[1] = 0;
      out.length = u32(pos + 4);
      pos += 8;
    } else {
      out.vr[0] = static_cast<char>(data[pos + 4]);
      out.vr[1] = static_cast<char>(data[pos + 5]);
      static const char *const kLong[] = {"OB", "OD", "OF", "OL", "OV", "OW", "SQ",
                                          "SV", "UC", "UN", "UR", "UT", "UV"};
      bool longForm = false;
      for (const char *v : kLong) longForm = longForm || (out.vr[0] == v[0] && out.vr[1] == v[1]);
      if (longForm) {
        if (!has(12)) return false;
        out.length = u32(pos + 8);
        pos += 12;
      } else {
        out.length = u16(pos + 6);
        pos += 8;
      }
    }
    out.value = pos;
    return true;
  }

  bool isSequence(const Element &e) const {
    return (e.vr[0] == 'S' && e.vr[1] == 'Q') ||
           (e.length == kUndefined && (e.vr[0] == 0 || (e.vr[0] == 'U' && e.vr[1] == 'N')));
  }

  /// Skip a sequence of undefined length, items included.
  bool skipUndefinedSequence(int depth) {
    if (depth > kMaxNesting) return false;
    for (;;) {
      Element item;
      if (!header(item)) return false;
      if (item.tag == tag(0xFFFE, 0xE0DD)) return true; // sequence end
      if (item.tag != tag(0xFFFE, 0xE000)) return false;
      if (item.length != kUndefined) {
        if (!has(item.length)) return false;
        pos += item.length;
        continue;
      }
      // An item of undefined length: elements up to the item delimiter.
      for (;;) {
        Element e;
        if (!header(e)) return false;
        if (e.tag == tag(0xFFFE, 0xE00D)) break;
        if (!skipValue(e, depth + 1)) return false;
      }
    }
  }

  bool skipValue(const Element &e, int depth) {
    if (e.length == kUndefined) {
      if (!isSequence(e)) return false;
      return skipUndefinedSequence(depth);
    }
    if (!has(e.length)) return false;
    pos += e.length;
    return true;
  }
};

inline std::string text(const std::uint8_t *p, std::size_t n) {
  std::string s(reinterpret_cast<const char *>(p), n);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
  std::size_t a = 0;
  while (a < s.size() && s[a] == ' ') ++a;
  return s.substr(a);
}

/// The first value of a backslash-separated decimal or integer string.
inline std::optional<double> number(const std::string &s) {
  const std::string first = s.substr(0, s.find('\\'));
  if (first.empty()) return std::nullopt;
  char *end = nullptr;
  const double v = std::strtod(first.c_str(), &end);
  if (end == first.c_str() || !std::isfinite(v)) return std::nullopt;
  return v;
}

/// PS3.5 G.3.1 PackBits decoding of one RLE segment into exactly `count` bytes.
inline bool unpackBits(const std::uint8_t *p, std::size_t n, std::size_t count,
                       std::vector<std::uint8_t> &out) {
  out.clear();
  out.reserve(count);
  std::size_t i = 0;
  while (out.size() < count && i < n) {
    const auto header = static_cast<std::int8_t>(p[i++]);
    if (header >= 0) {
      const std::size_t run = std::size_t(header) + 1;
      if (i + run > n) return false;
      out.insert(out.end(), p + i, p + i + std::min(run, count - out.size()));
      i += run;
    } else if (header != -128) {
      const std::size_t run = std::size_t(1 - header);
      if (i >= n) return false;
      out.insert(out.end(), std::min(run, count - out.size()), p[i++]);
    }
  }
  return out.size() == count;
}

struct Image {
  std::uint32_t rows = 0, columns = 0, frames = 1;
  std::uint32_t samples = 1, bitsAllocated = 0, bitsStored = 0, highBit = 0;
  bool isSigned = false, planar = false;
  std::string photometric;
  double slope = 1.0, intercept = 0.0;
  std::optional<double> windowCenter, windowWidth;
  std::string transferSyntax;
  // Native pixel data, or the RLE fragments of an encapsulated one.
  const std::uint8_t *pixels = nullptr;
  std::size_t pixelBytes = 0;
  std::vector<std::pair<const std::uint8_t *, std::size_t>> fragments;
};

/// Read the elements the decoder needs from a dataset.
inline bool readDataset(Reader &r, Image &img) {
  while (r.pos < r.size) {
    detail::Element e;
    if (!r.header(e)) return false;
    if (e.tag == tag(0x7FE0, 0x0010)) {
      if (e.length != kUndefined) {
        if (!r.has(e.length)) return false;
        img.pixels = r.data + e.value;
        img.pixelBytes = e.length;
        return true;
      }
      // Encapsulated: a Basic Offset Table item, then fragment items.
      bool first = true;
      for (;;) {
        Element item;
        if (!r.header(item)) return false;
        if (item.tag == tag(0xFFFE, 0xE0DD)) return true;
        if (item.tag != tag(0xFFFE, 0xE000) || item.length == kUndefined ||
            !r.has(item.length))
          return false;
        if (!first) img.fragments.emplace_back(r.data + item.value, item.length);
        first = false;
        r.pos += item.length;
      }
    }
    if (e.length != kUndefined && !r.has(e.length)) return false;
    const std::uint8_t *v = r.data + e.value;
    const auto us = [&]() -> std::uint32_t { return e.length >= 2 ? r.u16(e.value) : 0; };
    switch (e.tag) {
    case tag(0x0028, 0x0002): img.samples = us(); break;
    case tag(0x0028, 0x0004): img.photometric = text(v, e.length); break;
    case tag(0x0028, 0x0006): img.planar = us() == 1; break;
    case tag(0x0028, 0x0008):
      if (auto f = number(text(v, e.length)); f && *f >= 1.0 && *f <= 4096.0)
        img.frames = static_cast<std::uint32_t>(*f);
      else
        return false;
      break;
    case tag(0x0028, 0x0010): img.rows = us(); break;
    case tag(0x0028, 0x0011): img.columns = us(); break;
    case tag(0x0028, 0x0100): img.bitsAllocated = us(); break;
    case tag(0x0028, 0x0101): img.bitsStored = us(); break;
    case tag(0x0028, 0x0102): img.highBit = us(); break;
    case tag(0x0028, 0x0103): img.isSigned = us() == 1; break;
    case tag(0x0028, 0x1050): img.windowCenter = number(text(v, e.length)); break;
    case tag(0x0028, 0x1051): img.windowWidth = number(text(v, e.length)); break;
    case tag(0x0028, 0x1052):
      if (auto b = number(text(v, e.length))) img.intercept = *b;
      break;
    case tag(0x0028, 0x1053):
      if (auto m = number(text(v, e.length))) img.slope = *m;
      break;
    default: break;
    }
    if (!r.skipValue(e, 0)) return false;
  }
  return false; // no pixel data
}

/// One stored sample, masked to BitsStored and sign-extended.
inline double storedValue(std::uint32_t raw, const Image &img) {
  const std::uint32_t stored = img.bitsStored;
  const std::uint32_t shift = img.highBit + 1 - stored;
  std::uint32_t v = raw >> shift;
  if (stored < 32) v &= (std::uint32_t(1) << stored) - 1;
  if (img.isSigned && stored > 0 && (v >> (stored - 1)) & 1u) {
    const std::int64_t extended = std::int64_t(v) - (std::int64_t(1) << stored);
    return static_cast<double>(extended);
  }
  return static_cast<double>(v);
}

} // namespace detail

/// Decode DICOM bytes into an RGBA8 volume (TexturePixels::depth = frames);
/// nullopt when the file is malformed or uses an unsupported feature.
inline std::optional<x3d::runtime::extract::TexturePixels>
decodeDicom(const std::uint8_t *bytes, std::size_t n) {
  using detail::Element;
  using detail::Image;
  using detail::kUndefined;
  using detail::Reader;
  using detail::readDataset;
  using detail::storedValue;
  using detail::tag;
  using detail::text;
  using detail::unpackBits;
  if (!isDicom(bytes, n)) return std::nullopt;
  Image img;

  // File meta information: explicit VR little endian, group 0002.
  Reader meta{bytes, n, 132, true, false};
  while (meta.has(4) && meta.u16(meta.pos) == 0x0002) {
    Element e;
    if (!meta.header(e) || e.length == kUndefined || !meta.has(e.length)) return std::nullopt;
    if (e.tag == tag(0x0002, 0x0010)) img.transferSyntax = text(bytes + e.value, e.length);
    meta.pos += e.length;
  }

  const std::string &ts = img.transferSyntax;
  Reader r{bytes, n, meta.pos, true, false};
  std::string inflated;
  if (ts == "1.2.840.10008.1.2") {
    r.explicitVr = false;
  } else if (ts == "1.2.840.10008.1.2.2") {
    r.bigEndian = true;
  } else if (ts == "1.2.840.10008.1.2.1.99") {
    try {
      inflated = x3d::codec::inflateRaw(std::string_view(
          reinterpret_cast<const char *>(bytes + meta.pos), n - meta.pos));
    } catch (const std::bad_alloc &) {
      throw;
    } catch (...) {
      return std::nullopt;
    }
    r = Reader{reinterpret_cast<const std::uint8_t *>(inflated.data()), inflated.size(), 0,
               true, false};
  } else if (ts != "1.2.840.10008.1.2.1" && ts != "1.2.840.10008.1.2.5") {
    return std::nullopt; // JPEG, JPEG-LS, JPEG 2000 and others
  }
  const bool rle = ts == "1.2.840.10008.1.2.5";
  if (!readDataset(r, img)) return std::nullopt;

  const bool mono = img.photometric == "MONOCHROME1" || img.photometric == "MONOCHROME2";
  const bool colour = img.photometric == "RGB" || img.photometric == "YBR_FULL";
  if (!(mono && img.samples == 1) && !(colour && img.samples == 3)) return std::nullopt;
  if (img.bitsAllocated != 8 && img.bitsAllocated != 16 && img.bitsAllocated != 32)
    return std::nullopt;
  if (colour && img.bitsAllocated != 8) return std::nullopt;
  if (img.bitsStored == 0) img.bitsStored = img.bitsAllocated;
  if (img.highBit == 0 && img.bitsStored > 1) img.highBit = img.bitsStored - 1;
  if (img.bitsStored > img.bitsAllocated || img.highBit >= img.bitsAllocated ||
      img.highBit + 1 < img.bitsStored)
    return std::nullopt;

  constexpr std::uint64_t kMaxSide = 4096, kMaxTexels = std::uint64_t(1) << 28;
  const std::uint64_t w = img.columns, h = img.rows, d = img.frames;
  if (w == 0 || h == 0 || w > kMaxSide || h > kMaxSide || d > kMaxSide ||
      w * h * d > kMaxTexels)
    return std::nullopt;
  const std::uint64_t perFrame = w * h * img.samples;
  const std::uint32_t sampleBytes = img.bitsAllocated / 8;

  // Every sample of every frame as stored, frame-major, pixel-interleaved.
  std::vector<std::uint32_t> raw(static_cast<std::size_t>(perFrame * d));
  // Native data is little endian except under Explicit VR Big Endian; RLE
  // segments hold the most significant byte first.
  const auto word = [&](const std::uint8_t *p) -> std::uint32_t {
    std::uint32_t v = 0;
    for (std::uint32_t b = 0; b < sampleBytes; ++b)
      v |= std::uint32_t(p[r.bigEndian ? b : sampleBytes - 1 - b]) << (8 * (sampleBytes - 1 - b));
    return v;
  };
  if (!rle) {
    if (!img.pixels || img.pixelBytes / sampleBytes < perFrame * d) return std::nullopt;
    for (std::uint64_t f = 0; f < d; ++f)
      for (std::uint64_t i = 0; i < perFrame; ++i) {
        // Colour-by-plane stores all of one sample before the next.
        std::uint64_t at = i;
        if (img.planar && img.samples == 3) at = (i % 3) * (w * h) + i / 3;
        raw[f * perFrame + i] = word(img.pixels + (f * perFrame + at) * sampleBytes);
      }
  } else {
    if (img.fragments.size() != d) return std::nullopt; // one fragment per frame
    const std::uint32_t segments = img.samples * sampleBytes;
    std::vector<std::uint8_t> segment;
    for (std::uint64_t f = 0; f < d; ++f) {
      const auto [p, len] = img.fragments[f];
      if (len < 64) return std::nullopt;
      const auto le32 = [p = p](std::size_t at) {
        return std::uint32_t(p[at]) | std::uint32_t(p[at + 1]) << 8 |
               std::uint32_t(p[at + 2]) << 16 | std::uint32_t(p[at + 3]) << 24;
      };
      if (le32(0) != segments) return std::nullopt;
      for (std::uint32_t s = 0; s < segments; ++s) {
        const std::uint32_t begin = le32(4 + 4 * s);
        const std::uint32_t end = s + 1 < segments ? le32(8 + 4 * s) : std::uint32_t(len);
        if (begin < 64 || begin > end || end > len) return std::nullopt;
        if (!unpackBits(p + begin, end - begin, static_cast<std::size_t>(w * h), segment))
          return std::nullopt;
        // Segment s holds byte (s % sampleBytes) of sample (s / sampleBytes),
        // most significant first.
        const std::uint32_t sample = s / sampleBytes;
        const std::uint32_t shift = 8 * (sampleBytes - 1 - s % sampleBytes);
        for (std::uint64_t i = 0; i < w * h; ++i)
          raw[f * perFrame + i * img.samples + sample] |= std::uint32_t(segment[i]) << shift;
      }
    }
  }

  x3d::runtime::extract::TexturePixels out;
  out.width = static_cast<std::uint32_t>(w);
  out.height = static_cast<std::uint32_t>(h);
  out.depth = static_cast<std::uint32_t>(d);
  out.components = img.samples;
  out.rgba.resize(static_cast<std::size_t>(w * h * d) * 4);
  // The first stored row is the top of the image: write it last.
  const auto texel = [&](std::uint64_t f, std::uint64_t i) {
    const std::uint64_t y = h - 1 - i / w, x = i % w;
    return out.rgba.data() + ((f * h + y) * w + x) * 4;
  };

  if (colour) {
    const bool ybr = img.photometric == "YBR_FULL";
    for (std::uint64_t f = 0; f < d; ++f)
      for (std::uint64_t i = 0; i < w * h; ++i) {
        const std::uint32_t *s = &raw[f * perFrame + i * 3];
        double c[3] = {double(s[0]), double(s[1]), double(s[2])};
        if (ybr) { // PS3.3 C.7.6.3.1.2, full-range YCbCr
          const double y = c[0], cb = c[1] - 128.0, cr = c[2] - 128.0;
          c[0] = y + 1.402 * cr;
          c[1] = y - 0.344136 * cb - 0.714136 * cr;
          c[2] = y + 1.772 * cb;
        }
        std::uint8_t *px = texel(f, i);
        for (int k = 0; k < 3; ++k)
          px[k] = static_cast<std::uint8_t>(std::clamp(std::lround(c[k]), 0L, 255L));
        px[3] = 255;
      }
    return out;
  }

  // Monochrome: modality values, then the window or the volume range.
  std::vector<double> values(raw.size());
  double lo = std::numeric_limits<double>::max(), hi = std::numeric_limits<double>::lowest();
  for (std::size_t i = 0; i < raw.size(); ++i) {
    values[i] = storedValue(raw[i], img) * img.slope + img.intercept;
    if (!std::isfinite(values[i])) continue; // a huge slope overflows
    lo = std::min(lo, values[i]);
    hi = std::max(hi, values[i]);
  }
  const bool windowed = img.windowCenter && img.windowWidth && *img.windowWidth >= 1.0;
  const bool invert = img.photometric == "MONOCHROME1";
  const auto to8 = [&](double v) -> std::uint8_t {
    double t;
    if (windowed) {
      const double c = *img.windowCenter - 0.5, width = *img.windowWidth - 1.0;
      if (v <= c - width / 2.0) t = 0.0;
      else if (v > c + width / 2.0) t = 255.0;
      else t = width > 0.0 ? ((v - c) / width + 0.5) * 255.0 : 255.0;
    } else {
      t = hi > lo ? (v - lo) / (hi - lo) * 255.0 : 0.0;
    }
    t += 0.5;
    // An overflowed value can make t NaN, which has no defined cast.
    const auto b = t > 0.0 ? static_cast<std::uint8_t>(std::min(t, 255.0)) : std::uint8_t{0};
    return invert ? std::uint8_t(255 - b) : b;
  };
  for (std::uint64_t f = 0; f < d; ++f)
    for (std::uint64_t i = 0; i < w * h; ++i) {
      std::uint8_t *px = texel(f, i);
      px[0] = px[1] = px[2] = to8(values[f * perFrame + i]);
      px[3] = 255;
    }
  return out;
}

} // namespace x3d::runtime::io::dicom

#endif // X3D_RUNTIME_IO_DICOM_DICOM_DECODE_HPP
