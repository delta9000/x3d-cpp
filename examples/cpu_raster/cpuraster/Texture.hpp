// Texture.hpp — a CPU sampler2D for the rasterizer. Builds an RGBA8 surface
// from the extraction seam's two inline pixel sources (PixelTexture SFImage, or
// an embedder-resolved TexturePixels via TextureRef::resolvedPixels) and
// samples it with bilinear filtering + repeat/clamp/mirror/border wrap, origin
// bottom-left (X3D == GL, no V-flip — same invariant the PoC honors).
//
// SAMPLER STATE: the §18.4.9 wrap/filter modes the extractor surfaces on
// TextureRef::extSampler are honored: REPEAT, CLAMP, CLAMP_TO_EDGE,
// CLAMP_TO_BOUNDARY (TextureProperties borderColor), and MIRRORED_REPEAT.
// Each mode clamps to its own §18.4.9 Table 18.7 range; under bilinear
// filtering CLAMP and CLAMP_TO_BOUNDARY let the outermost taps read the border
// colour, so CLAMP differs from CLAMP_TO_EDGE near the edge.
// Magnification NEAREST_PIXEL/FASTEST selects nearest-neighbor fetch;
// AVG_PIXEL/NICEST/DEFAULT stay bilinear. Footprint-aware minification uses
// optional generated mipmaps and up to 16 anisotropic samples.
//
// sRGB: color slots (BaseColor/Diffuse/Emissive/Specular) are authored sRGB;
// the PoC uploads them as GL_SRGB8_ALPHA8 so the GPU linearises on sample and
// the shaders read linear. We replicate that by decoding sRGB→linear AT SAMPLE
// TIME when `srgb` is set, so the ported shaders need no in-shader pow(2.2)
// (matching the GL path exactly). Data textures (Normal/ORM/Occlusion) sample
// raw (linear).
//
// Out-of-SDK consumer code. namespace x3d::cpuraster.
#ifndef X3D_CPURASTER_TEXTURE_HPP
#define X3D_CPURASTER_TEXTURE_HPP

#include "RenderItem.hpp" // ex::TextureRef / SFImage / TexturePixels
#include "Texture3D.hpp"  // ex::volumeOf / sampleVolume (§33)
#include "glsl.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace x3d::cpuraster {
using core::SFImage;
using core::SFVec3f; // SFImage etc. (ADR-0039 moved core types into x3d::core)
namespace ex = x3d::runtime::extract;

enum class CubeFace { Front, Back, Right, Left, Top, Bottom };
struct FaceSample { CubeFace face; glsl::vec2 uv; };

// Pick the cube face a direction pierces and the in-face UV. Faces (from the
// origin): front=-Z, back=+Z, right=+X, left=-X, top=+Y, bottom=-Y. UV
// orientation matches "image displayed normally in 2D" viewed from the origin
// (§Background). Background panoramas and §34 environment textures (Figure
// 34.1 uses the same six sides) share it. Pinned by skybox_test.
inline FaceSample cubeFaceUv(const glsl::vec3 &dir) {
  const float ax = std::fabs(dir.x), ay = std::fabs(dir.y), az = std::fabs(dir.z);
  auto remap = [](float a, float b) { // [-1,1] -> [0,1]
    return glsl::vec2{a * 0.5f + 0.5f, b * 0.5f + 0.5f};
  };
  if (az >= ax && az >= ay) {
    const float u = dir.x / az, v = dir.y / az;
    return dir.z < 0.0f ? FaceSample{CubeFace::Front, remap(u, v)}    // -Z
                        : FaceSample{CubeFace::Back, remap(-u, v)};   // +Z
  }
  if (ax >= ay) {
    const float u = -dir.z / ax, v = dir.y / ax;
    return dir.x > 0.0f ? FaceSample{CubeFace::Right, remap(-u, v)}   // +X
                        : FaceSample{CubeFace::Left, remap(u, v)};    // -X
  }
  const float u = dir.x / ay, v = -dir.z / ay;
  return dir.y > 0.0f ? FaceSample{CubeFace::Top, remap(u, -v)}       // +Y
                      : FaceSample{CubeFace::Bottom, remap(u, v)};    // -Y
}

class Texture {
public:
  // Wrap + interpolation state, modeled on a GL sampler object (§18.4.9).
  struct Sampler {
    ex::BoundaryMode wrapS = ex::BoundaryMode::Repeat;
    ex::BoundaryMode wrapT = ex::BoundaryMode::Repeat;
    glsl::vec4 borderColor{0.0f, 0.0f, 0.0f, 0.0f}; // CLAMP_TO_BOUNDARY border.
    bool nearestMagnification = false;
    ex::MinFilter minification = ex::MinFilter::Default;
    bool generateMipmaps = false;
    float anisotropy = 1;
  };

  Texture() = default;

  bool valid() const { return w_ > 0 && h_ > 0; }
  // Holds something to sample: a 2D image, a §33 volume or a §34 cube.
  bool bound() const { return valid() || isCube() || isVolume(); }
  // §34 environment texture: six 2D faces sampled by direction (sampleCube).
  bool isCube() const { return cube_ != nullptr; }
  int width() const { return w_; }
  int height() const { return h_; }

  // Build from a decoded RGBA8 buffer (tightly packed, bottom-left origin).
  static Texture fromRGBA8(const std::uint8_t *rgba, int w, int h, bool repeatS,
                           bool repeatT, bool srgb) {
    Sampler s;
    s.wrapS = repeatS ? ex::BoundaryMode::Repeat : ex::BoundaryMode::ClampToEdge;
    s.wrapT = repeatT ? ex::BoundaryMode::Repeat : ex::BoundaryMode::ClampToEdge;
    return fromRGBA8(rgba, w, h, s, srgb);
  }

  static Texture fromRGBA8(const std::uint8_t *rgba, int w, int h,
                           const Sampler &sampler, bool srgb) {
    Texture t;
    if (!rgba || w <= 0 || h <= 0) return t;
    t.w_ = w;
    t.h_ = h;
    t.sampler_ = sampler;
    t.srgb_ = srgb;
    t.data_.assign(rgba, rgba + static_cast<std::size_t>(w) * h * 4);
    // A single texel is constant under both filters unless a tap can
    // reach the border. Keep multi-tap anisotropic accumulation as-is.
    const auto inside = [](ex::BoundaryMode mode) {
      return mode == ex::BoundaryMode::Repeat || mode == ex::BoundaryMode::MirroredRepeat ||
             mode == ex::BoundaryMode::ClampToEdge;
    };
    if (w == 1 && h == 1 && sampler.anisotropy <= 1 &&
        inside(sampler.wrapS) && inside(sampler.wrapT))
      t.constant_ = t.texel(0, 0);
    if (sampler.generateMipmaps) {
      const Texture *previous = &t;
      while (previous->w_ > 1 || previous->h_ > 1) {
        Texture level;
        level.w_ = std::max(1, previous->w_ / 2);
        level.h_ = std::max(1, previous->h_ / 2);
        level.srgb_ = srgb;
        level.sampler_ = sampler;
        level.sampler_.generateMipmaps = false;
        level.data_.resize(static_cast<std::size_t>(level.w_) * level.h_ * 4);
        for (int y = 0; y < level.h_; ++y)
          for (int x = 0; x < level.w_; ++x)
            for (int c = 0; c < 4; ++c) {
              unsigned sum = 0;
              for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i)
                  sum +=
                      previous->data_[(static_cast<std::size_t>(std::min(
                                           previous->h_ - 1, 2 * y + j)) *
                                           previous->w_ +
                                       std::min(previous->w_ - 1, 2 * x + i)) *
                                          4 +
                                      c];
              level
                  .data_[(static_cast<std::size_t>(y) * level.w_ + x) * 4 + c] =
                  static_cast<std::uint8_t>((sum + 2) / 4);
            }
        t.mipmaps_.push_back(std::move(level));
        previous = &t.mipmaps_.back();
      }
    }
    return t;
  }

  // Build from an inline X3D SFImage (1..4 components, bottom-up == GL, no flip).
  static Texture fromSFImage(const SFImage &img, bool repeatS, bool repeatT,
                             bool srgb) {
    Sampler s;
    s.wrapS = repeatS ? ex::BoundaryMode::Repeat : ex::BoundaryMode::ClampToEdge;
    s.wrapT = repeatT ? ex::BoundaryMode::Repeat : ex::BoundaryMode::ClampToEdge;
    return fromSFImage(img, s, srgb);
  }

  static Texture fromSFImage(const SFImage &img, const Sampler &sampler,
                             bool srgb) {
    const int w = img.width, h = img.height, nc = img.numComponents;
    if (w <= 0 || h <= 0 || nc < 1 || nc > 4) return {};
    if (img.data.size() < static_cast<std::size_t>(w) * h * nc) return {};
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4, 255);
    for (int i = 0; i < w * h; ++i) {
      const std::uint8_t *p = img.data.data() + static_cast<std::size_t>(i) * nc;
      std::uint8_t r = 0, g = 0, b = 0, a = 255;
      switch (nc) {
        case 1: r = g = b = p[0]; break;
        case 2: r = g = b = p[0]; a = p[1]; break;
        case 3: r = p[0]; g = p[1]; b = p[2]; break;
        case 4: r = p[0]; g = p[1]; b = p[2]; a = p[3]; break;
      }
      rgba[i * 4 + 0] = r; rgba[i * 4 + 1] = g;
      rgba[i * 4 + 2] = b; rgba[i * 4 + 3] = a;
    }
    return fromRGBA8(rgba.data(), w, h, sampler, srgb);
  }

  // Resolve a TextureRef to a CPU texture using only the seam's inline sources:
  //   Source::Inline  -> SFImage pixels.
  //   Source::Url     -> resolvedPixels (the embedder-decoded RGBA8 the SDK
  //                      threaded on, when a TextureResolver was wired).
  // Anything else (unresolved Url, Movie, pending) -> invalid (caller falls back
  // to the flat material color, exactly like the PoC white-fallback).
  //
  // The §18.4.9 wrap/filter state comes from ref.extSampler (populated by
  // TextureExtract::enrichTextureRefs; when no TextureProperties is present it
  // derives Repeat/ClampToEdge from the texture's repeatS/T — see
  // extendedSamplerOf). The legacy repeatS/T bools are the same information.
  static Texture fromRef(const ex::TextureRef &ref, bool srgb) {
    using Src = ex::TextureRef::Source;
    const Sampler s = samplerOf(ref);
    if (ref.source == Src::Inline)
      return fromSFImage(ref.inlinePixels, s, srgb);
    // Source::Tex3D (§33): one RGBA8 volume (PixelTexture3D, ImageTexture3D
    // or ComposedTexture3D), sampled with sample3D at (s, t, r).
    if (ref.source == Src::Tex3D) return fromVolumeRef(ref, srgb);
    if (ref.source == Src::Cube) return fromCubeRef(ref, srgb);
    // Url: the host's decode; Rendered (§18.4.7): the image the renderer drew.
    if ((ref.source == Src::Url || ref.source == Src::Rendered) &&
        ref.resolvedPixels.ready() && !ref.resolvedPixels.pixels->rgba.empty()) {
      const auto &p = *ref.resolvedPixels.pixels;
      return fromRGBA8(p.rgba.data(), static_cast<int>(p.width),
                       static_cast<int>(p.height), s, srgb);
    }
    return {};
  }

  // §34.4.1 ComposedCubeMapTexture: each face resolves like a 2D texture.
  // §34.4.3 ImageCubeMapTexture: one resolved image of six layers. Both come
  // in the order front, back, left, right, top, bottom; stored in CubeFace
  // order. Faces are clamped (§34.4.1 ignores repeatS/T).
  static Texture fromCubeRef(const ex::TextureRef &ref, bool srgb) {
    static constexpr CubeFace order[] = {CubeFace::Front, CubeFace::Back,
                                         CubeFace::Left,  CubeFace::Right,
                                         CubeFace::Top,   CubeFace::Bottom};
    auto faces = std::make_shared<std::array<Texture, 6>>();
    if (ref.cubeFaces.empty()) {
      if (!ref.resolvedPixels.ready() || ref.resolvedPixels.pixels->layers != 6)
        return {}; // pending, failed or not a cube image: flat colour.
      const auto &p = *ref.resolvedPixels.pixels;
      const std::size_t layer = static_cast<std::size_t>(p.width) * p.height * 4;
      if (p.rgba.size() < layer * 6) return {};
      Sampler s = samplerOf(ref);
      s.wrapS = s.wrapT = ex::BoundaryMode::ClampToEdge;
      for (std::size_t i = 0; i < 6; ++i)
        (*faces)[static_cast<std::size_t>(order[i])] =
            fromRGBA8(p.rgba.data() + layer * i, static_cast<int>(p.width),
                      static_cast<int>(p.height), s, srgb);
      Texture t;
      t.cube_ = std::move(faces);
      return t;
    }
    for (std::size_t i = 0; i < ref.cubeFaces.size() && i < 6; ++i) {
      ex::TextureRef face = ref.cubeFaces[i];
      face.extSampler.boundaryModeS = face.extSampler.boundaryModeT =
          ex::BoundaryMode::ClampToEdge;
      (*faces)[static_cast<std::size_t>(order[i])] = fromRef(face, srgb);
    }
    Texture t;
    t.cube_ = std::move(faces);
    return t;
  }

  // GLSL texture(samplerCube, dir): the face `dir` pierces, bilinear within
  // it. An unresolved face samples white, like an unresolved 2D texture.
  glsl::vec4 sampleCube(const glsl::vec3 &dir) const {
    if (!cube_ || (dir.x == 0 && dir.y == 0 && dir.z == 0)) return {1, 1, 1, 1};
    const FaceSample fs = cubeFaceUv(dir);
    return (*cube_)[static_cast<std::size_t>(fs.face)].sample(fs.uv);
  }

  // A §33 3D texture: trilinear (nearest under NEAREST_PIXEL/FASTEST
  // magnification) under the texture's three boundary modes, after the
  // appearance's 3D texture transform.
  static Texture fromVolumeRef(const ex::TextureRef &ref, bool srgb) {
    Texture t;
    auto v = ex::volumeOf(ref);
    if (!v || v->empty()) return t;
    t.w_ = static_cast<int>(v->width);
    t.h_ = static_cast<int>(v->height);
    t.srgb_ = srgb;
    t.sampler_ = samplerOf(ref);
    t.volume_ = std::make_shared<const ex::Volume3D>(std::move(*v));
    ex::TextureRef r;
    r.extSampler = ref.extSampler;
    r.texture3DMatrix = ref.texture3DMatrix;
    t.volumeRef_ = std::make_shared<const ex::TextureRef>(std::move(r));
    return t;
  }
  bool isVolume() const { return volume_ != nullptr; }

  // GLSL texture(sampler3D, vec3) at an untransformed (s, t, r).
  glsl::vec4 sample3D(const glsl::vec3 &str) const {
    if (!volume_) return {1, 1, 1, 1};
    const ex::TextureRef &r = *volumeRef_;
    const SFVec3f c = ex::applyTexture3DMatrix(r, SFVec3f{str.x, str.y, str.z});
    const bool linear = !sampler_.nearestMagnification;
    const auto at = ex::volumeLookup(*volume_, c, r.extSampler, linear);
    const auto &[x, y, z] = at.coordinate;
    const auto s = ex::sampleVolume(*volume_, x, y, z, at.repeat[0], at.repeat[1],
                                    at.repeat[2], linear);
    glsl::vec4 out{s[0], s[1], s[2], s[3]};
    if (srgb_) { out.x = srgbToLinear(out.x); out.y = srgbToLinear(out.y); out.z = srgbToLinear(out.z); }
    return at.border > 0.0f ? lerp(out, sampler_.borderColor, at.border) : out;
  }

  // GLSL texture(sampler2D, vec2) — wrapped, filtered, sRGB-decoded if color.
  glsl::vec4 sample(glsl::vec2 uv) const {
    if (constant_) return *constant_;
    if (!valid()) return {1, 1, 1, 1};
    // Continuous texel coords (GL samples at texel centers, +0.5).
    float fx = wrapf(uv.x, sampler_.wrapS, w_) * w_ - 0.5f;
    float fy = wrapf(uv.y, sampler_.wrapT, h_) * h_ - 0.5f;
    if (sampler_.nearestMagnification) // GL_NEAREST: texel whose center is nearest.
      return nearestTexel(fx, fy);
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - x0, ty = fy - y0;
    glsl::vec4 c00 = texel(x0, y0), c10 = texel(x0 + 1, y0);
    glsl::vec4 c01 = texel(x0, y0 + 1), c11 = texel(x0 + 1, y0 + 1);
    glsl::vec4 a = lerp(c00, c10, tx), b = lerp(c01, c11, tx);
    return lerp(a, b, ty);
  }

  // With identical filters, one tap and one level, every footprint samples
  // the same UV. Generated coordinates then need no neighbouring evaluations.
  bool usesFootprint() const {
    return sampler_.anisotropy > 1 || !mipmaps_.empty() ||
           sampler_.nearestMagnification != minIsNearest(sampler_.minification);
  }

  // Footprint-aware §18.4.9 filtering. Maximum supported anisotropy is 16.
  glsl::vec4 sample(glsl::vec2 uv, glsl::vec2 dx, glsl::vec2 dy) const {
    if (constant_) return *constant_;
    if (!usesFootprint()) return sample(uv);
    if (!valid())
      return {1, 1, 1, 1};
    float lx = std::sqrt(dx.x * dx.x * w_ * w_ + dx.y * dx.y * h_ * h_);
    float ly = std::sqrt(dy.x * dy.x * w_ * w_ + dy.y * dy.y * h_ * h_);
    float major = std::max(lx, ly), minor = std::max(std::min(lx, ly), 1.0f);
    if (major <= 1)
      return sample(uv);
    int taps = static_cast<int>(std::ceil(
        std::min(major / minor, std::clamp(sampler_.anisotropy, 1.0f, 16.0f))));
    float lod = std::log2(std::max(major / taps, 1.0f));
    auto axis = lx >= ly ? dx : dy;
    glsl::vec4 result{};
    for (int i = 0; i < taps; ++i)
      result =
          result + sampleMinified(uv + axis * ((i + 0.5f) / taps - 0.5f), lod);
    return result * (1.0f / taps);
  }

  // Map a §18.4.9 sampler descriptor onto the CPU sampler state.
  static Sampler samplerOf(const ex::TextureRef &ref) {
    Sampler s;
    s.wrapS = ref.extSampler.boundaryModeS;
    s.wrapT = ref.extSampler.boundaryModeT;
    const auto &c = ref.extSampler.borderColor;
    s.borderColor = {c.r, c.g, c.b, c.a};
    s.nearestMagnification = magIsNearest(ref.extSampler.magnificationFilter);
    s.minification = ref.extSampler.minificationFilter;
    s.generateMipmaps = ref.extSampler.generateMipmaps;
    s.anisotropy = ref.extSampler.anisotropicDegree;
    return s;
  }

private:
  // The texel nearest a location given in texel-centre units (-0.5 at s = 0).
  // §18.2.3: s = 1 is the image's last pixel, so a coordinate CLAMP holds at 1
  // reads that pixel, not the border beyond it.
  glsl::vec4 nearestTexel(float fx, float fy) const {
    const auto index = [](float location, int n, ex::BoundaryMode mode) {
      const int i = static_cast<int>(std::floor(location + 0.5f));
      return mode == ex::BoundaryMode::Clamp && i >= n ? n - 1 : i;
    };
    return texel(index(fx, w_, sampler_.wrapS), index(fy, h_, sampler_.wrapT));
  }

  glsl::vec4 sampleMinified(glsl::vec2 uv, float lod) const {
    using F = ex::MinFilter;
    F f = sampler_.minification;
    const bool nearest = minIsNearest(f);
    bool mip = f == F::AvgPixelAvgMipmap || f == F::AvgPixelNearestMipmap ||
               f == F::NearestPixelAvgMipmap ||
               f == F::NearestPixelNearestMipmap;
    bool linearMip = f == F::AvgPixelAvgMipmap || f == F::NearestPixelAvgMipmap;
    auto at = [&](int i) {
      const Texture &level =
          i == 0 ? *this : mipmaps_[static_cast<std::size_t>(i - 1)];
      float x = wrapf(uv.x, level.sampler_.wrapS, level.w_) * level.w_ - 0.5f;
      float y = wrapf(uv.y, level.sampler_.wrapT, level.h_) * level.h_ - 0.5f;
      if (nearest)
        return level.nearestTexel(x, y);
      int ix = static_cast<int>(std::floor(x)),
          iy = static_cast<int>(std::floor(y));
      return lerp(
          lerp(level.texel(ix, iy), level.texel(ix + 1, iy), x - ix),
          lerp(level.texel(ix, iy + 1), level.texel(ix + 1, iy + 1), x - ix),
          y - iy);
    };
    if (!mip || mipmaps_.empty())
      return at(0);
    lod = std::clamp(lod, 0.0f, static_cast<float>(mipmaps_.size()));
    if (!linearMip)
      return at(static_cast<int>(std::floor(lod + 0.5f)));
    int low = static_cast<int>(std::floor(lod));
    return lerp(at(low),
                at(std::min(low + 1, static_cast<int>(mipmaps_.size()))),
                lod - low);
  }
  // NEAREST_PIXEL / FASTEST fetch the nearest texel; AVG_PIXEL / NICEST /
  // DEFAULT interpolate (bilinear).
  static bool magIsNearest(ex::MagFilter f) {
    return f == ex::MagFilter::NearestPixel || f == ex::MagFilter::Fastest;
  }
  static bool minIsNearest(ex::MinFilter f) {
    using F = ex::MinFilter;
    return f == F::NearestPixel || f == F::NearestPixelAvgMipmap ||
           f == F::NearestPixelNearestMipmap || f == F::Fastest;
  }

  // Map a texture coordinate to [0,1] (wrapped) or into the mode's clamp range
  // (§18.4.9 Table 18.7), given the axis texel count N:
  //   CLAMP              -> [0, 1]
  //   CLAMP_TO_EDGE      -> [1/(2N), 1 - 1/(2N)]
  //   CLAMP_TO_BOUNDARY  -> [-1/(2N), 1 + 1/(2N)]
  //   MIRRORED_REPEAT    -> mirrored, then clamped as CLAMP_TO_EDGE.
  // CLAMP and CLAMP_TO_BOUNDARY let bilinear taps reach outside the image there,
  // where `texel` reads the border colour (CLAMP_TO_EDGE never does).
  static float wrapf(float c, ex::BoundaryMode m, int n) {
    const float half = 0.5f / static_cast<float>(n);
    switch (m) {
      case ex::BoundaryMode::Repeat:
        return c - std::floor(c);
      case ex::BoundaryMode::MirroredRepeat: {
        const float f = c - std::floor(c);
        const int i = static_cast<int>(std::floor(c));
        return glsl::clampf((i & 1) ? (1.0f - f) : f, half, 1.0f - half);
      }
      case ex::BoundaryMode::Clamp:
        return glsl::clampf(c, 0.0f, 1.0f);
      case ex::BoundaryMode::ClampToEdge:
        return glsl::clampf(c, half, 1.0f - half);
      case ex::BoundaryMode::ClampToBoundary:
        return glsl::clampf(c, -half, 1.0f + half);
    }
    return glsl::clampf(c, 0.0f, 1.0f);
  }

  static float srgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f
                         : std::pow((c + 0.055f) / 1.055f, 2.4f);
  }
  static glsl::vec4 lerp(glsl::vec4 a, glsl::vec4 b, float t) {
    return {glsl::mixf(a.x, b.x, t), glsl::mixf(a.y, b.y, t),
            glsl::mixf(a.z, b.z, t), glsl::mixf(a.w, b.w, t)};
  }
  // Wrap/clamp an integer texel index per the axis boundary mode. Sets `border`
  // when the index falls outside the image and the mode reads the border colour
  // (CLAMP / CLAMP_TO_BOUNDARY); REPEAT / MIRRORED_REPEAT wrap and CLAMP_TO_EDGE
  // clamps to the edge texel, both staying inside the image.
  static int wrapIndex(int x, int n, ex::BoundaryMode m, bool &border) {
    border = false;
    if (x >= 0 && x < n) return x;
    switch (m) {
      case ex::BoundaryMode::Repeat:
        return ((x % n) + n) % n;
      case ex::BoundaryMode::MirroredRepeat: {
        const int period = 2 * n;
        const int k = ((x % period) + period) % period;
        return k < n ? k : (period - 1 - k);
      }
      case ex::BoundaryMode::ClampToEdge:
        return x < 0 ? 0 : n - 1;
      default: // Clamp / ClampToBoundary: an out-of-image tap reads the border.
        border = true;
        return 0;
    }
  }
  // Fetch a texel with integer wrap, decode to float (sRGB→linear if color).
  glsl::vec4 texel(int x, int y) const {
    bool bx = false, by = false;
    x = wrapIndex(x, w_, sampler_.wrapS, bx);
    y = wrapIndex(y, h_, sampler_.wrapT, by);
    if (bx || by) return sampler_.borderColor;
    const std::size_t i = (static_cast<std::size_t>(y) * w_ + x) * 4;
    float r = data_[i + 0] / 255.0f, g = data_[i + 1] / 255.0f,
          b = data_[i + 2] / 255.0f, a = data_[i + 3] / 255.0f;
    if (srgb_) { r = srgbToLinear(r); g = srgbToLinear(g); b = srgbToLinear(b); }
    return {r, g, b, a};
  }

  int w_ = 0, h_ = 0;
  bool srgb_ = false;
  std::optional<glsl::vec4> constant_;
  Sampler sampler_;
  std::vector<Texture> mipmaps_;
  std::vector<std::uint8_t> data_; // RGBA8, bottom-left origin.
  std::shared_ptr<const std::array<Texture, 6>> cube_; // CubeFace order.
  std::shared_ptr<const ex::Volume3D> volume_;          // §33 3D texture.
  std::shared_ptr<const ex::TextureRef> volumeRef_;     // its sampler + transform.
};

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_TEXTURE_HPP
