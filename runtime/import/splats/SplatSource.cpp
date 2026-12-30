// SplatSource.cpp — 3DGS .ply, SuperSplat compressed .ply and Niantic .spz.
//
// Formats, as their reference implementations write them:
//   3DGS .ply   one float row per splat: x y z, f_dc_0..2, f_rest_* (all red
//               coefficients, then green, then blue), opacity (logit),
//               scale_0..2 (natural log), rot_0..3 (w x y z)
//   compressed  `chunk` rows with the bounds of 256 splats, four packed words
//               per splat and optional 8-bit f_rest_*
//   .spz        quantised columns in one gzip member (versions 1 to 3) or one
//               zstd frame per column (version 4)
// Spherical harmonics use the 3DGS basis, which is KHR_gaussian_splatting's.
#include "SplatSource.hpp"

#include "FilePath.hpp"
#include "Inflate.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <utility>

extern "C" {
std::size_t x3d_ZSTD_decompress(void *dst, std::size_t capacity, const void *src, std::size_t size);
}

namespace x3d::runtime::importer {
namespace {

using Bytes = std::span<const std::uint8_t>;

constexpr float kY00 = 0.2820947917738781f;
constexpr std::size_t kMaxPlyHeader = std::size_t{64} << 10;

std::uint32_t u32(const std::uint8_t *p) {
  return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}
std::uint64_t u64(const std::uint8_t *p) {
  return u32(p) | static_cast<std::uint64_t>(u32(p + 4)) << 32;
}

// ------------------------------------------------------------------ splats

/// Columns of `count` splats of `degree`, filled through `put`.
struct Cloud {
  ImportMesh mesh;
  std::size_t kept = 0, dropped = 0;

  Cloud(std::size_t count, int degree) {
    mesh.topology = ImportMesh::Topology::Points;
    ImportSplats &s = mesh.splats.emplace();
    mesh.positions.resize(count);
    s.scales.resize(count);
    s.rotations.resize(count);
    s.opacities.resize(count);
    s.sh.assign(static_cast<std::size_t>((degree + 1) * (degree + 1)), std::vector<Vec3>(count));
  }

  /// Adds one splat; one with a value that is not finite is dropped.
  void put(const Vec3 &centre, const Vec3 &scale, const Vec4 &q, float opacity, const Vec3 *sh) {
    ImportSplats &s = *mesh.splats;
    const auto finite = [](const Vec3 &v) {
      return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    bool ok = finite(centre) && finite(scale) && std::isfinite(length) && std::isfinite(opacity);
    for (std::size_t k = 0; ok && k < s.sh.size(); ++k) ok = finite(sh[k]);
    if (!ok) {
      ++dropped;
      return;
    }
    mesh.positions[kept] = centre;
    s.scales[kept] = scale;
    s.rotations[kept] = length > 0 ? Vec4{q.x / length, q.y / length, q.z / length, q.w / length}
                                   : Vec4{0, 0, 0, 1};
    s.opacities[kept] = opacity;
    for (std::size_t k = 0; k < s.sh.size(); ++k) s.sh[k][kept] = sh[k];
    ++kept;
  }

  ImportMesh finish(ImportWarnings &warnings) {
    if (dropped) {
      warnings.push_back({ImportWarning::Content::Geometry, ImportWarning::Effect::Dropped,
                          std::to_string(dropped) + " splats with values that are not finite are dropped", dropped});
      ImportSplats &s = *mesh.splats;
      mesh.positions.resize(kept);
      s.scales.resize(kept);
      s.rotations.resize(kept);
      s.opacities.resize(kept);
      for (auto &c : s.sh) c.resize(kept);
    }
    if (!kept) throw std::runtime_error("no usable splats");
    return std::move(mesh);
  }
};

/// Spherical-harmonic degree of `rest` coefficients past degree 0 (-1: none).
/// Degree 4 is read as 3, the highest X3D has.
int degreeOf(std::size_t rest, ImportWarnings &warnings) {
  for (int d = 0; d <= 4; ++d)
    if (rest == static_cast<std::size_t>(d * (d + 2))) {
      if (d == 4) warnings.push_back({ImportWarning::Content::Material, ImportWarning::Effect::Dropped,
                                       "degree 4 spherical harmonics are not read; degrees 0 to 3 are"});
      return std::min(d, 3);
    }
  return -1;
}

// --------------------------------------------------------------------- PLY

struct PlyProperty {
  std::string name;
  char type = 0; ///< b B h H i I f d, as Python's struct names them
  std::size_t offset = 0;
};
struct PlyElement {
  std::string name;
  std::size_t count = 0, stride = 0;
  bool list = false;
  std::vector<PlyProperty> properties;

  const PlyProperty *find(std::string_view property, std::string_view types) const {
    for (const auto &p : properties)
      if (p.name == property) return types.find(p.type) == types.npos ? nullptr : &p;
    return nullptr;
  }
  const PlyProperty &need(std::string_view property, std::string_view types) const {
    if (const auto *p = find(property, types)) return *p;
    throw std::runtime_error("PLY: " + name + " has no usable property " + std::string(property));
  }
};
struct PlyHeader {
  std::string format;
  std::vector<PlyElement> elements;
  std::size_t size = 0; ///< bytes up to the data, 0 when end_header is missing

  const PlyElement *find(std::string_view name) const {
    for (const auto &e : elements)
      if (e.name == name) return &e;
    return nullptr;
  }
};

bool isPly(Bytes b) { return b.size() > 4 && !std::memcmp(b.data(), "ply", 3) && (b[3] == '\n' || b[3] == '\r'); }

std::pair<char, std::size_t> plyType(std::string_view t) {
  static constexpr struct {
    std::string_view a, b;
    char type;
    std::size_t size;
  } kTypes[] = {{"char", "int8", 'b', 1},   {"uchar", "uint8", 'B', 1},  {"short", "int16", 'h', 2},
                {"ushort", "uint16", 'H', 2}, {"int", "int32", 'i', 4},    {"uint", "uint32", 'I', 4},
                {"float", "float32", 'f', 4}, {"double", "float64", 'd', 8}};
  for (const auto &k : kTypes)
    if (t == k.a || t == k.b) return {k.type, k.size};
  throw std::runtime_error("PLY: unknown property type " + std::string(t));
}

PlyHeader readPlyHeader(Bytes bytes) {
  PlyHeader h;
  std::string_view text(reinterpret_cast<const char *>(bytes.data()), std::min(bytes.size(), kMaxPlyHeader));
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t end = text.find('\n', at);
    if (end == text.npos) break;
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    std::array<std::string_view, 4> word{};
    std::size_t words = 0;
    for (std::size_t p = 0; words < word.size() && (p = line.find_first_not_of(" \t\r", p)) != line.npos;) {
      const std::size_t stop = std::min(line.find_first_of(" \t\r", p), line.size());
      word[words++] = line.substr(p, stop - p);
      p = stop;
    }
    if (word[0] == "end_header") {
      h.size = at;
      break;
    }
    if (word[0] == "format") {
      h.format = word[1];
    } else if (word[0] == "element") {
      PlyElement &e = h.elements.emplace_back();
      e.name = word[1];
      for (char c : word[2]) {
        if (c < '0' || c > '9' || e.count > SIZE_MAX / 16) throw std::runtime_error("PLY: bad element count");
        e.count = e.count * 10 + static_cast<std::size_t>(c - '0');
      }
    } else if (word[0] == "property" && !h.elements.empty()) {
      PlyElement &e = h.elements.back();
      if (word[1] == "list") {
        e.list = true;
        continue;
      }
      const auto [type, size] = plyType(word[1]);
      e.properties.push_back({std::string(word[2]), type, e.stride});
      e.stride += size;
    }
  }
  return h;
}

bool isSplatHeader(const PlyHeader &h) {
  const PlyElement *v = h.find("vertex");
  if (!v) return false;
  const auto has = [&](const char *name) { return v->find(name, "bBhHiIfd") != nullptr; };
  return (has("f_dc_0") && has("scale_0") && has("rot_0") && has("opacity")) ||
         (h.find("chunk") && has("packed_position"));
}

float plyFloat(const std::uint8_t *row, const PlyProperty &p) {
  row += p.offset;
  return p.type == 'f' ? std::bit_cast<float>(u32(row)) : static_cast<float>(std::bit_cast<double>(u64(row)));
}

/// The bounds of a chunk's column: `lo` and `hi` properties of its row.
struct Bounds {
  const PlyProperty &lo, &hi;
  float at(const std::uint8_t *row, float t) const {
    return plyFloat(row, lo) * (1 - t) + plyFloat(row, hi) * t;
  }
};
float unorm(std::uint32_t word, int shift, int bits) {
  const std::uint32_t mask = (1u << bits) - 1;
  return static_cast<float>(word >> shift & mask) / static_cast<float>(mask);
}

ImportMesh readCompressedPly(const PlyHeader &h, const std::uint8_t *chunks, const std::uint8_t *rows,
                             const std::uint8_t *shRows, ImportWarnings &warnings) {
  const PlyElement &chunk = *h.find("chunk"), &vertex = *h.find("vertex"), *sh = h.find("sh");
  if (chunk.count < (vertex.count + 255) / 256) throw std::runtime_error("PLY: too few chunk rows");
  const auto bounds = [&](std::string axis) {
    return Bounds{chunk.need("min_" + axis, "f"), chunk.need("max_" + axis, "f")};
  };
  const Bounds px = bounds("x"), py = bounds("y"), pz = bounds("z");
  const Bounds sx = bounds("scale_x"), sy = bounds("scale_y"), sz = bounds("scale_z");
  // Files older than the colour bounds quantise colour over [0, 1].
  std::vector<Bounds> color;
  if (chunk.find("min_r", "f"))
    for (const char *c : {"r", "g", "b"}) color.push_back(bounds(c));
  const std::size_t position = vertex.need("packed_position", "I").offset;
  const std::size_t rotation = vertex.need("packed_rotation", "I").offset;
  const std::size_t scale = vertex.need("packed_scale", "I").offset;
  const std::size_t rgba = vertex.need("packed_color", "I").offset;
  std::vector<std::size_t> rest;
  while (sh)
    if (const auto *p = sh->find("f_rest_" + std::to_string(rest.size()), "B")) rest.push_back(p->offset);
    else break;
  const std::size_t each = rest.size() / 3;
  const int degree = degreeOf(each, warnings);
  if (degree < 0 || rest.size() % 3 || (!rest.empty() && sh->count < vertex.count))
    throw std::runtime_error("PLY: incomplete spherical harmonics");

  Cloud cloud(vertex.count, degree);
  std::array<Vec3, 16> c{};
  for (std::size_t i = 0; i < vertex.count; ++i) {
    const std::uint8_t *row = rows + i * vertex.stride, *b = chunks + (i / 256) * chunk.stride;
    const std::uint32_t p = u32(row + position), r = u32(row + rotation);
    const std::uint32_t s = u32(row + scale), k = u32(row + rgba);
    // The three smaller components in w x y z order, the largest one's index on top.
    std::array<float, 4> q{};
    float sum = 0;
    for (std::uint32_t j = 0, shift = 20; j < 4; ++j) {
      if (j == r >> 30) continue;
      q[j] = (unorm(r, static_cast<int>(shift), 10) - 0.5f) * std::numbers::sqrt2_v<float>;
      sum += q[j] * q[j];
      shift -= 10;
    }
    q[r >> 30] = std::sqrt(std::max(0.0f, 1 - sum));
    std::array<float, 3> dc{unorm(k, 24, 8), unorm(k, 16, 8), unorm(k, 8, 8)};
    for (std::size_t j = 0; j < 3; ++j) dc[j] = ((color.empty() ? dc[j] : color[j].at(b, dc[j])) - 0.5f) / kY00;
    c[0] = {dc[0], dc[1], dc[2]};
    const auto coefficient = [&](std::size_t j) {
      const std::uint8_t v = shRows[i * sh->stride + rest[j]];
      return ((v == 0 ? 0.0f : v == 255 ? 1.0f : (v + 0.5f) / 256) - 0.5f) * 8;
    };
    for (std::size_t j = 1; j < static_cast<std::size_t>((degree + 1) * (degree + 1)); ++j)
      c[j] = {coefficient(j - 1), coefficient(each + j - 1), coefficient(2 * each + j - 1)};
    cloud.put({px.at(b, unorm(p, 21, 11)), py.at(b, unorm(p, 11, 10)), pz.at(b, unorm(p, 0, 11))},
              {std::exp(sx.at(b, unorm(s, 21, 11))), std::exp(sy.at(b, unorm(s, 11, 10))),
               std::exp(sz.at(b, unorm(s, 0, 11)))},
              {q[1], q[2], q[3], q[0]}, unorm(k, 0, 8), c.data());
  }
  return cloud.finish(warnings);
}

ImportMesh readPly(Bytes bytes, ImportWarnings &warnings) {
  const PlyHeader h = readPlyHeader(bytes);
  if (!h.size) throw std::runtime_error("PLY: header has no end_header");
  if (!isSplatHeader(h)) throw std::runtime_error("PLY: no Gaussian splat properties");
  if (h.format != "binary_little_endian")
    throw std::runtime_error("PLY: " + h.format + " splats are not read, binary_little_endian ones are");
  // Start of each element's rows, all inside the file.
  const auto rowsOf = [&](std::string_view name) -> const std::uint8_t * {
    std::size_t at = h.size;
    for (const auto &e : h.elements) {
      if (e.list) break;
      if (e.stride && e.count > (bytes.size() - at) / e.stride)
        throw std::runtime_error("PLY: " + e.name + " data is truncated");
      if (e.name == name) return bytes.data() + at;
      at += e.count * e.stride;
    }
    if (h.find(name)) throw std::runtime_error("PLY: a list element precedes " + std::string(name));
    return nullptr;
  };
  const PlyElement &v = *h.find("vertex");
  const std::uint8_t *rows = rowsOf("vertex");
  if (v.find("packed_position", "I")) return readCompressedPly(h, rowsOf("chunk"), rows, rowsOf("sh"), warnings);

  const auto need = [&](const char *name) { return v.need(name, "fd"); };
  const std::array<PlyProperty, 3> centre{need("x"), need("y"), need("z")};
  const std::array<PlyProperty, 3> dc{need("f_dc_0"), need("f_dc_1"), need("f_dc_2")};
  const std::array<PlyProperty, 4> q{need("rot_0"), need("rot_1"), need("rot_2"), need("rot_3")};
  const PlyProperty opacity = need("opacity"), s0 = need("scale_0"), s1 = need("scale_1");
  const PlyProperty *s2 = v.find("scale_2", "fd"); // absent in 2DGS captures: flat splats
  std::vector<PlyProperty> rest;
  while (const auto *p = v.find("f_rest_" + std::to_string(rest.size()), "fd")) rest.push_back(*p);
  const std::size_t each = rest.size() / 3;
  const int degree = degreeOf(each, warnings);
  if (degree < 0 || rest.size() % 3) throw std::runtime_error("PLY: incomplete spherical harmonics");

  Cloud cloud(v.count, degree);
  std::array<Vec3, 16> c{};
  for (std::size_t i = 0; i < v.count; ++i, rows += v.stride) {
    const auto f = [rows](const PlyProperty &p) { return plyFloat(rows, p); };
    c[0] = {f(dc[0]), f(dc[1]), f(dc[2])};
    for (std::size_t j = 1; j < static_cast<std::size_t>((degree + 1) * (degree + 1)); ++j)
      c[j] = {f(rest[j - 1]), f(rest[each + j - 1]), f(rest[2 * each + j - 1])};
    cloud.put({f(centre[0]), f(centre[1]), f(centre[2])},
              {std::exp(f(s0)), std::exp(f(s1)), s2 ? std::exp(f(*s2)) : 0.0f},
              {f(q[1]), f(q[2]), f(q[3]), f(q[0])}, 1 / (1 + std::exp(-f(opacity))), c.data());
  }
  return cloud.finish(warnings);
}

// --------------------------------------------------------------------- SPZ

constexpr std::uint32_t kNgsp = 0x5053474e;

float halfFloat(const std::uint8_t *p) {
  const int h = p[0] | p[1] << 8, e = h >> 10 & 31, m = h & 1023;
  const float v = e == 31 ? (m ? std::nanf("") : HUGE_VALF)
                          : std::ldexp(static_cast<float>(e ? m | 1024 : m), (e ? e : 1) - 25);
  return h & 0x8000 ? -v : v;
}

} // namespace

ImportMesh decodeSpz(Bytes bytes, std::size_t &budget, ImportWarnings &warnings,
                     unsigned &axes) {
  std::string inflated;
  Bytes data = bytes;
  const bool gzip = bytes.size() >= 2 && bytes[0] == 0x1f && bytes[1] == 0x8b;
  if (gzip) {
    inflated = x3d::codec::inflateGzip({reinterpret_cast<const char *>(bytes.data()), bytes.size()}, budget);
    budget -= inflated.size();
    data = {reinterpret_cast<const std::uint8_t *>(inflated.data()), inflated.size()};
  }
  const std::size_t headerSize = gzip ? 16 : 32;
  if (data.size() < headerSize || u32(data.data()) != kNgsp)
    throw std::runtime_error("SPZ: no NGSP header");
  const std::uint32_t version = u32(&data[4]), count = u32(&data[8]);
  const unsigned stored = data[12], fraction = data[13], flags = data[14];
  if (version < 1 || version > 4 || gzip == (version == 4))
    throw std::runtime_error("SPZ: version " + std::to_string(version) + " is not read");
  if (stored > 4 || fraction > 30 || count == 0) throw std::runtime_error("SPZ: invalid header");

  // Columns in file order: centres, alphas, colours, scales, rotations, SH.
  const std::size_t rest = stored * (stored + 2), n = count;
  const std::array<std::size_t, 6> width{version == 1 ? 6u : 9u, 1, 3, 3, version >= 3 ? 4u : 3u, rest * 3};
  std::size_t each = 0;
  for (std::size_t w : width) each += w;
  std::array<const std::uint8_t *, 6> column{};
  std::vector<std::uint8_t> unpacked;
  Bytes extensions;
  if (gzip) {
    if (n > (data.size() - headerSize) / each) throw std::runtime_error("SPZ: truncated data");
    const std::uint8_t *at = data.data() + headerSize;
    for (std::size_t c = 0; c < 6; at += width[c++] * n) column[c] = at;
    extensions = data.subspan(headerSize + n * each);
  } else {
    if (n > budget / each)
      throw ParseResourceLimitError("SPZ: " + std::to_string(n) + " splats exceed the decode budget");
    const std::size_t streams = data[15], toc = u32(&data[16]);
    if (streams != (rest ? 6u : 5u) || toc < headerSize || toc > data.size() ||
        data.size() - toc < streams * 16)
      throw std::runtime_error("SPZ: invalid stream table");
    extensions = data.subspan(headerSize, toc - headerSize);
    std::size_t at = toc + streams * 16;
    for (std::size_t c = 0; c < streams; ++c) {
      const std::uint64_t packed = u64(&data[toc + c * 16]);
      if (packed > data.size() - at || u64(&data[toc + c * 16 + 8]) != width[c] * n)
        throw std::runtime_error("SPZ: invalid stream table");
      at += static_cast<std::size_t>(packed);
    }
    budget -= n * each;
    unpacked.resize(n * each);
    at = toc + streams * 16;
    std::uint8_t *out = unpacked.data();
    for (std::size_t c = 0; c < streams; ++c) {
      const auto packed = static_cast<std::size_t>(u64(&data[toc + c * 16]));
      if (x3d_ZSTD_decompress(out, width[c] * n, data.data() + at, packed) != width[c] * n)
        throw std::runtime_error("SPZ: corrupt zstd stream");
      column[c] = out;
      out += width[c] * n;
      at += packed;
    }
  }

  // SPZ_ADOBE_coordinate_system is the one extension that changes the splats.
  axes = kSpzRightUpBack;
  while ((flags & 2) && extensions.size() >= 8) {
    const std::uint32_t type = u32(extensions.data()), size = u32(&extensions[4]);
    if (size > extensions.size() - 8) throw std::runtime_error("SPZ: truncated extension");
    if (type == 0xADBE0003u && size >= 4)
      if (const std::uint32_t a = u32(&extensions[8]); a >= 1 && a <= 16) axes = a;
    extensions = extensions.subspan(8 + size);
  }

  const int degree = degreeOf(rest, warnings);
  std::array<float, 256> scale{};
  for (std::size_t i = 0; i < 256; ++i) scale[i] = std::exp(static_cast<float>(i) / 16 - 10);
  const float unit = std::ldexp(1.0f, -static_cast<int>(fraction));
  Cloud cloud(n, degree);
  std::array<Vec3, 16> c{};
  for (std::size_t i = 0; i < n; ++i) {
    const auto coordinate = [&](std::size_t k) {
      const std::uint8_t *p = column[0] + i * width[0] + k * (width[0] / 3);
      if (version == 1) return halfFloat(p);
      const std::int32_t v = static_cast<std::int32_t>((p[0] | p[1] << 8 | static_cast<std::uint32_t>(p[2]) << 16) << 8) >> 8;
      return static_cast<float>(v) * unit;
    };
    const std::uint8_t *rgb = column[2] + i * 3, *s = column[3] + i * 3, *r = column[4] + i * width[4];
    std::array<float, 4> q{}; // x y z w
    float sum = 0;
    std::size_t largest = 3;
    if (version >= 3) {
      // Sign and 9-bit magnitude of the three smaller components, last one lowest.
      std::uint32_t word = u32(r);
      largest = word >> 30;
      for (std::size_t k = 4; k-- > 0;) {
        if (k == largest) continue;
        q[k] = static_cast<float>(word & 511) / 511 * (std::numbers::sqrt2_v<float> / 2) * (word & 512 ? -1.0f : 1.0f);
        sum += q[k] * q[k];
        word >>= 10;
      }
    } else {
      for (std::size_t k = 0; k < 3; ++k) {
        q[k] = static_cast<float>(r[k]) / 127.5f - 1;
        sum += q[k] * q[k];
      }
    }
    q[largest] = std::sqrt(std::max(0.0f, 1 - sum));
    const auto dc = [](std::uint8_t v) { return (static_cast<float>(v) / 255 - 0.5f) / 0.15f; };
    c[0] = {dc(rgb[0]), dc(rgb[1]), dc(rgb[2])};
    const std::uint8_t *sh = column[5] + i * width[5];
    const auto coefficient = [](std::uint8_t v) { return (static_cast<float>(v) - 128) / 128; };
    for (std::size_t k = 1; k < static_cast<std::size_t>((degree + 1) * (degree + 1)); ++k)
      c[k] = {coefficient(sh[3 * k - 3]), coefficient(sh[3 * k - 2]), coefficient(sh[3 * k - 1])};
    cloud.put({coordinate(0), coordinate(1), coordinate(2)}, {scale[s[0]], scale[s[1]], scale[s[2]]},
              {q[0], q[1], q[2], q[3]}, static_cast<float>(column[1][i]) / 255, c.data());
  }
  return cloud.finish(warnings);
}

void mirrorSplats(ImportMesh &mesh, unsigned mask) {
  if (!(mask & 7)) return;
  const float x = mask & 1 ? -1.0f : 1.0f, y = mask & 2 ? -1.0f : 1.0f, z = mask & 4 ? -1.0f : 1.0f;
  ImportSplats &s = *mesh.splats;
  for (Vec3 &p : mesh.positions) p = {p.x * x, p.y * y, p.z * z};
  for (Vec4 &q : s.rotations) q = {q.x * y * z, q.y * x * z, q.z * x * y, q.w};
  // The axes each basis function (Splats.hpp, splatColor) is odd in.
  static constexpr std::array<unsigned, 16> odd{0, 2, 4, 1, 3, 6, 0, 5, 0, 2, 7, 2, 4, 1, 4, 1};
  for (std::size_t k = 0; k < s.sh.size() && k < odd.size(); ++k)
    if (std::popcount(odd[k] & mask) & 1)
      for (Vec3 &c : s.sh[k]) c = {-c.x, -c.y, -c.z};
}

bool isSplatBytes(Bytes b) {
  if (b.size() >= 2 && b[0] == 0x1f && b[1] == 0x8b) return true;
  if (b.size() >= 4 && u32(b.data()) == kNgsp) return true;
  if (!isPly(b)) return false;
  try {
    return isSplatHeader(readPlyHeader(b));
  } catch (const std::runtime_error &) {
    return false;
  }
}

ImportScene SplatSource::loadMemory(Bytes bytes, const std::string &name) {
  ImportScene scene;
  ImportNode node;
  node.meshIndices.push_back(0);
  try {
    if (isPly(bytes)) {
      // 3DGS captures use COLMAP's axes: right, down, front.
      scene.meshes.push_back(readPly(bytes, scene.warnings));
      mirrorSplats(scene.meshes[0], 6);
    } else {
      unsigned axes = 0;
      std::size_t budget = spzDecodeBudget(bytes.size());
      scene.meshes.push_back(decodeSpz(bytes, budget, scene.warnings, axes));
      // The low three bits of axes - 1 are set for right, up and front. The
      // values past 8 swap up and front first; the node turns those back.
      mirrorSplats(scene.meshes[0], (axes - 1) ^ (kSpzRightUpBack - 1));
      if (axes > 8)
        node.trs = Trs{{0, 0, 0}, {-std::numbers::sqrt2_v<float> / 2, 0, 0, std::numbers::sqrt2_v<float> / 2}, {1, 1, 1}};
    }
  } catch (const ::x3d::ParseResourceLimitError &) {
    throw;
  } catch (const std::runtime_error &e) {
    throw std::runtime_error((name.empty() ? "" : name + ": ") + e.what());
  }
  scene.meshes[0].name = pathText(utf8Path(name).stem());
  scene.nodes.push_back(std::move(node));
  scene.roots.push_back(0);
  return scene;
}

ImportScene SplatSource::load(const std::string &path) {
  std::ifstream in(utf8Path(path), std::ios::binary | std::ios::ate);
  const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : -1;
  if (size < 0) throw std::runtime_error("cannot open '" + path + "'");
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  in.seekg(0);
  if (!in.read(reinterpret_cast<char *>(bytes.data()), size)) throw std::runtime_error("cannot read '" + path + "'");
  return loadMemory(bytes, path);
}

} // namespace x3d::runtime::importer
