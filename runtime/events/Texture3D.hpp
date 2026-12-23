// §33 Texturing3D for consumers: one RGBA8 volume for any X3DTexture3DNode
// ref, trilinear sampling, the 3D texture coordinates of a mesh (authored or
// the §33.2.4 default) and the 3D texture transform.
//
//   volumeOf(ref)        PixelTexture3D, ImageTexture3D and ComposedTexture3D
//                        as width x height x depth RGBA8 texels, x fastest.
//   sampleVolume(...)    trilinear or nearest sample with per-axis wrapping.
//   volumeLookup(...)    where a ref's boundary modes make sampleVolume read.
//   texCoords3Of(mesh)   MeshData::texcoords3, or the bounding-box default
//                        (texture3DBoxDefault) or the 2D coordinates.
//   applyTexture3DMatrix TextureRef::texture3DMatrix applied to (s, t, r).
//   cubeLookupDirection  the direction a §34 cube-map ref is sampled along
//                        (TextureRef::generatedCube documents the rule).
#ifndef X3D_RUNTIME_EXTRACT_TEXTURE_3D_HPP
#define X3D_RUNTIME_EXTRACT_TEXTURE_3D_HPP

#include "RenderItem.hpp"
#include "TextureResolver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace x3d::runtime::extract {

/// An RGBA8 volume: texel (x, y, z) at ((z * height + y) * width + x) * 4,
/// texel (0, 0, 0) at texture coordinate (0, 0, 0).
struct Volume3D {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t depth = 0;
  /// Colour channels of the source (1 intensity, 2 + alpha, 3 RGB, 4 RGBA).
  std::uint32_t components = 0;
  std::vector<std::uint8_t> rgba;
  bool empty() const { return width == 0 || height == 0 || depth == 0; }
};

namespace detail_texture3d {

inline void expand(const std::uint8_t *p, std::uint32_t nc, std::uint8_t *out) {
  switch (nc) {
  case 1: out[0] = out[1] = out[2] = p[0]; out[3] = 255; break;
  case 2: out[0] = out[1] = out[2] = p[0]; out[3] = p[1]; break;
  case 3: out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = 255; break;
  default: std::copy_n(p, 4, out); break;
  }
}

/// width * height * depth, or nullopt when it exceeds `limit` (checked one
/// factor at a time, so a huge header cannot wrap size_t).
inline std::optional<std::size_t> texelCount(std::uint32_t width, std::uint32_t height,
                                             std::uint32_t depth, std::size_t limit) {
  std::size_t n = 1;
  for (const std::uint32_t f : {width, height, depth}) {
    if (f == 0) return std::size_t{0};
    if (n > limit / f) return std::nullopt;
    n *= f;
  }
  return n;
}

// A complete volume has one layer and an exact RGBA8 payload for its depth.
inline bool isDecodedVolume(const TexturePixels &p) {
  if (p.layers != 1 || p.rgba.size() % 4 != 0) return false;
  const std::size_t pixels = p.rgba.size() / 4;
  const auto count = texelCount(p.width, p.height, p.depth, pixels);
  return count && *count > 0 && *count == pixels;
}

/// One 2D slice of a ComposedTexture3D as RGBA8 (nullopt when not decoded).
inline std::optional<TexturePixels> sliceOf(const TextureRef &slice) {
  if (slice.source == TextureRef::Source::Inline) {
    const SFImage &img = slice.inlinePixels;
    const int nc = img.numComponents;
    if (img.width <= 0 || img.height <= 0 || nc < 1 || nc > 4 ||
        img.data.size() < static_cast<std::size_t>(img.width) * img.height * nc)
      return std::nullopt;
    TexturePixels p;
    p.width = static_cast<std::uint32_t>(img.width);
    p.height = static_cast<std::uint32_t>(img.height);
    p.components = static_cast<std::uint32_t>(nc);
    p.rgba.resize(static_cast<std::size_t>(img.width) * img.height * 4);
    for (std::size_t i = 0; i < static_cast<std::size_t>(img.width) * img.height; ++i)
      expand(img.data.data() + i * nc, static_cast<std::uint32_t>(nc), p.rgba.data() + i * 4);
    return p;
  }
  if (slice.resolvedPixels.ready() && !slice.resolvedPixels.pixels->rgba.empty()) {
    const TexturePixels &p = *slice.resolvedPixels.pixels;
    const auto n = texelCount(p.width, p.height, 1, p.rgba.size() / 4);
    if (!n || *n == 0) return std::nullopt; // buffer shorter than its size claims
    return p;
  }
  return std::nullopt;
}

} // namespace detail_texture3d

/// The volume of a Source::Tex3D ref, or nullopt when it has none yet (an
/// ImageTexture3D still loading or failed, or a ComposedTexture3D with an
/// undecoded slice). A ComposedTexture3D takes its size from the first slice;
/// a slice of another size is sampled to it (nearest).
inline std::optional<Volume3D> volumeOf(const TextureRef &ref) {
  using detail_texture3d::expand;
  if (ref.source != TextureRef::Source::Tex3D) return std::nullopt;
  Volume3D v;
  if (!ref.tex3dSlices.empty()) { // ComposedTexture3D
    std::vector<TexturePixels> slices;
    for (const TextureRef &s : ref.tex3dSlices) {
      auto p = detail_texture3d::sliceOf(s);
      if (!p) return std::nullopt;
      slices.push_back(std::move(*p));
    }
    v.width = slices[0].width;
    v.height = slices[0].height;
    v.depth = static_cast<std::uint32_t>(slices.size());
    v.components = 0;
    v.rgba.resize(static_cast<std::size_t>(v.width) * v.height * v.depth * 4);
    for (std::uint32_t z = 0; z < v.depth; ++z) {
      const TexturePixels &p = slices[z];
      v.components = std::max(v.components, p.components);
      for (std::uint32_t y = 0; y < v.height; ++y)
        for (std::uint32_t x = 0; x < v.width; ++x) {
          const std::uint32_t sx = x * p.width / v.width, sy = y * p.height / v.height;
          std::copy_n(p.rgba.data() + (static_cast<std::size_t>(sy) * p.width + sx) * 4, 4,
                      v.rgba.data() +
                          ((static_cast<std::size_t>(z) * v.height + y) * v.width + x) * 4);
        }
    }
    return v;
  }
  if (!ref.tex3d.texels.empty()) { // PixelTexture3D
    const Texture3DDesc &d = ref.tex3d;
    // The header sizes come from the file: bound the texel count by the data
    // actually present before multiplying by the component count.
    if (d.numComponents < 1 || d.numComponents > 4) return std::nullopt;
    const auto count = detail_texture3d::texelCount(d.width, d.height, d.depth,
                                                    d.texels.size() / d.numComponents);
    if (!count || *count == 0) return std::nullopt;
    const std::size_t n = *count;
    v.width = d.width;
    v.height = d.height;
    v.depth = d.depth;
    v.components = d.numComponents;
    v.rgba.resize(n * 4);
    for (std::size_t i = 0; i < n; ++i)
      expand(d.texels.data() + i * d.numComponents, d.numComponents, v.rgba.data() + i * 4);
    return v;
  }
  if (ref.resolvedPixels.ready()) { // ImageTexture3D
    const TexturePixels &p = *ref.resolvedPixels.pixels;
    if (!detail_texture3d::isDecodedVolume(p)) return std::nullopt;
    v.width = p.width;
    v.height = p.height;
    v.depth = p.depth;
    v.components = p.components;
    v.rgba = p.rgba;
    return v;
  }
  return std::nullopt;
}

/// Sample `v` at (s, t, r): trilinear when `linear`, else nearest. Each axis
/// repeats when its flag is set and clamps to the edge otherwise. Returns RGBA
/// in [0, 1]; an empty volume samples opaque white.
inline std::array<float, 4> sampleVolume(const Volume3D &v, float s, float t, float r,
                                         bool repeatS, bool repeatT, bool repeatR,
                                         bool linear = true) {
  if (v.empty()) return {1, 1, 1, 1};
  const std::uint32_t dims[3] = {v.width, v.height, v.depth};
  const bool rep[3] = {repeatS, repeatT, repeatR};
  // Texel indices are cast to long: reduce each coordinate first, so a NaN,
  // infinite or huge one cannot overflow the cast. A repeating axis keeps its
  // fractional part (same texel modulo the size); a clamped axis only needs
  // [-1, 2]; a non-finite coordinate samples 0.
  const auto reduce = [&](float x, int axis) {
    if (!std::isfinite(x)) return 0.0f;
    return rep[axis] ? x - std::floor(x) : std::clamp(x, -1.0f, 2.0f);
  };
  const float c[3] = {reduce(s, 0), reduce(t, 1), reduce(r, 2)};
  auto wrap = [&](long i, int axis) -> std::uint32_t {
    const long n = static_cast<long>(dims[axis]);
    if (rep[axis]) return static_cast<std::uint32_t>(((i % n) + n) % n);
    return static_cast<std::uint32_t>(std::clamp<long>(i, 0, n - 1));
  };
  auto texel = [&](std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    return v.rgba.data() + ((static_cast<std::size_t>(z) * v.height + y) * v.width + x) * 4;
  };
  std::array<float, 4> out{};
  if (!linear) {
    std::uint32_t idx[3];
    for (int a = 0; a < 3; ++a)
      idx[a] = wrap(static_cast<long>(std::floor(c[a] * static_cast<float>(dims[a]))), a);
    const std::uint8_t *p = texel(idx[0], idx[1], idx[2]);
    for (int k = 0; k < 4; ++k) out[k] = p[k] / 255.0f;
    return out;
  }
  long i0[3];
  float f[3];
  for (int a = 0; a < 3; ++a) {
    const float u = c[a] * static_cast<float>(dims[a]) - 0.5f;
    const float fl = std::floor(u);
    i0[a] = static_cast<long>(fl);
    f[a] = u - fl;
  }
  for (int corner = 0; corner < 8; ++corner) {
    float w = 1.0f;
    std::uint32_t idx[3];
    for (int a = 0; a < 3; ++a) {
      const int bit = (corner >> a) & 1;
      w *= bit ? f[a] : 1.0f - f[a];
      idx[a] = wrap(i0[a] + bit, a);
    }
    if (w == 0.0f) continue;
    const std::uint8_t *p = texel(idx[0], idx[1], idx[2]);
    for (int k = 0; k < 4; ++k) out[k] += w * (p[k] / 255.0f);
  }
  return out;
}

/// Where to sample a volume under the boundary modes of Table 18.7: pass
/// `coordinate` and `repeat` to sampleVolume, then mix `border` of
/// ExtendedSamplerParams::borderColor into the result.
struct VolumeLookup {
  std::array<float, 3> coordinate{};
  std::array<bool, 3> repeat{};
  float border = 0.0f;
};

/// The lookup of (s, t, r), already transformed, in `v` for `sampler`.
/// `linear` as for sampleVolume. CLAMP holds the coordinate in [0, 1], so a
/// trilinear sample reaches at most half a texel into the border, and
/// CLAMP_TO_BOUNDARY half a texel beyond the image, where it is all border.
inline VolumeLookup volumeLookup(const Volume3D &v, const SFVec3f &c,
                                 const ExtendedSamplerParams &sampler, bool linear) {
  VolumeLookup out;
  out.coordinate = {c.x, c.y, c.z};
  const BoundaryMode modes[3] = {sampler.boundaryModeS, sampler.boundaryModeT,
                                 sampler.boundaryModeR};
  const std::uint32_t sizes[3] = {v.width, v.height, v.depth};
  float inside = 1.0f;
  for (std::size_t a = 0; a < 3; ++a) {
    float &x = out.coordinate[a];
    out.repeat[a] = modes[a] == BoundaryMode::Repeat;
    if (modes[a] == BoundaryMode::MirroredRepeat) {
      const float period = x - 2.0f * std::floor(x * 0.5f);
      x = period > 1.0f ? 2.0f - period : period;
    } else if (modes[a] == BoundaryMode::Clamp || modes[a] == BoundaryMode::ClampToBoundary) {
      const float n = static_cast<float>(sizes[a]);
      if (!linear) {
        if (modes[a] == BoundaryMode::ClampToBoundary && (x < 0.0f || x >= 1.0f)) inside = 0.0f;
        continue;
      }
      const float reach = modes[a] == BoundaryMode::Clamp ? 0.0f : 0.5f / n;
      const float at = std::clamp(x, -reach, 1.0f + reach) * n;
      // The weight of the taps beyond the first or last texel.
      if (at < 0.5f) inside *= 0.5f + at;
      else if (at > n - 0.5f) inside *= n + 0.5f - at;
    }
  }
  out.border = 1.0f - inside;
  return out;
}

/// Whether §33.2.4's bounding-box 3D default applies to a material's
/// textures: only when Appearance.texture is an X3DTexture3DNode, or a
/// MultiTexture whose first child is one. A 3D texture in a material field or
/// a later MultiTexture stage keeps the standard (2D) default coordinates.
inline bool texture3DBoxDefault(const std::vector<TextureRef> &textures) {
  for (const TextureRef &t : textures)
    if (t.appearanceTexture && t.channel == 0) return t.source == TextureRef::Source::Tex3D;
  return false;
}

/// The 3D texture coordinate of each position of `mesh`: the authored ones
/// (MeshData::texcoords3, from TextureCoordinate3D/4D); else, when `boxDefault`
/// (texture3DBoxDefault), the §33.2.4 default over the mesh's bounding box,
/// each axis in [0, 1]: S left to right over x, T over y with the image's
/// first row on top (as for 2D textures), and R front (+z) to back (-z);
/// otherwise the standard 2D coordinates (MeshData::texcoords) with r = 0.
inline std::vector<SFVec3f> texCoords3Of(const MeshData &mesh, bool boxDefault = true) {
  if (mesh.texcoords3.size() == mesh.positions.size() && !mesh.texcoords3.empty())
    return mesh.texcoords3;
  std::vector<SFVec3f> out;
  if (mesh.positions.empty()) return out;
  if (!boxDefault) {
    out.reserve(mesh.positions.size());
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
      const SFVec2f st = i < mesh.texcoords.size() ? mesh.texcoords[i] : SFVec2f{0, 0};
      out.push_back({st.x, st.y, 0.0f});
    }
    return out;
  }
  SFVec3f lo = mesh.positions[0], hi = mesh.positions[0];
  for (const SFVec3f &p : mesh.positions) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  auto inv = [](float span) { return span > 0.0f ? 1.0f / span : 0.0f; };
  const float ix = inv(hi.x - lo.x), iy = inv(hi.y - lo.y), iz = inv(hi.z - lo.z);
  out.reserve(mesh.positions.size());
  for (const SFVec3f &p : mesh.positions)
    out.push_back({(p.x - lo.x) * ix, (p.y - lo.y) * iy, (hi.z - p.z) * iz});
  return out;
}

/// (s, t, r) after `ref.texture3DMatrix` (identity when the appearance has no
/// TextureTransform3D or TextureTransformMatrix3D). The matrix maps the
/// column vector (s, t, r, 1); a non-unit w divides.
inline SFVec3f applyTexture3DMatrix(const TextureRef &ref, const SFVec3f &c) {
  const auto &m = ref.texture3DMatrix.matrix;
  const float in[4] = {c.x, c.y, c.z, 1.0f};
  float o[4];
  for (int r = 0; r < 4; ++r)
    o[r] = m[r][0] * in[0] + m[r][1] * in[1] + m[r][2] * in[2] + m[r][3] * in[3];
  const float w = (o[3] != 0.0f) ? o[3] : 1.0f;
  return {o[0] / w, o[1] / w, o[2] / w};
}

/// Whether a TextureCoordinateGenerator mode yields an eye-space vector
/// (§18.4.8 Table 18.6), which a cube-map lookup carries to world space.
inline bool eyeSpaceTexCoordGen(TexCoordGenMode mode) {
  return mode == TexCoordGenMode::CameraSpaceNormal ||
         mode == TexCoordGenMode::CameraSpacePosition ||
         mode == TexCoordGenMode::CameraSpaceReflectionVector ||
         mode == TexCoordGenMode::CoordEye || mode == TexCoordGenMode::NoiseEye ||
         mode == TexCoordGenMode::SphereReflect;
}

/// The direction a Source::Cube ref is sampled along at one point (ADR-0108):
/// the ref's generator when it has one, else authored coordinates, else the
/// default reflection vector. `authored` is the mesh's TextureCoordinate3D/4D (s, t, r) there, or null
/// when the mesh has none. `generated` is the ref's generator vector (§18.4.8)
/// or, without a generator, the camera-space reflection vector; both in the
/// space their mode names. `eyeToWorld` is the inverse view matrix (only its
/// rotation is used). texture3DMatrix applies last.
inline SFVec3f cubeLookupDirection(const TextureRef &ref, const SFVec3f *authored,
                                   const SFVec3f &generated, const Mat4 &eyeToWorld) {
  SFVec3f d;
  if (ref.hasTexCoordGen)
    d = eyeSpaceTexCoordGen(ref.texCoordGen.mode) ? eyeToWorld.transformDirection(generated)
                                                  : generated;
  else if (authored) d = *authored;
  else d = eyeToWorld.transformDirection(generated);
  return applyTexture3DMatrix(ref, d);
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_TEXTURE_3D_HPP
