// VolumeTrace.hpp — a reference CPU evaluator of X3D §41 volume rendering
// over a VolumeDesc (Volume.hpp). namespace x3d::runtime::extract.
//
//   prepareVolume(desc)       decodes every texture of the descriptor once
//                             (3D textures with volumeOf, 2D transfer and
//                             weight functions as one-slice volumes).
//   traceVolume(prep, o, d)   casts one ray (volume-local origin and
//                             direction) through the box and returns the
//                             composited colour, straight (not premultiplied)
//                             alpha, over transparent black.
//   volumeTexCoord(desc, p)   the (s, t, r) of a volume-local point.
//
// The spec mandates no rendering technique (§41.2.1); this evaluator marches
// the ray front to back at one sample per voxel spacing (scaled by
// VolumeTraceOptions::stepScale), applies the render style chain to every
// sample (per-voxel lighting) and composites with opacity corrected for the
// step length. It is the behaviour the bundled renderers follow and the
// oracle their tests compare against. Choices the spec leaves open:
//
//   * The scalar field is the voxels' first component (luminance or red).
//     Its gradient is the central difference per voxel step; the derived
//     normal is the negated normalised gradient (pointing toward lower
//     values). An IsoSurfaceVolumeData gradients texture supplies the
//     gradient (RGB mapped from [0, 1] to [-1, 1]); a style's surfaceNormals
//     texture supplies the normal itself the same way.
//   * Where there is no gradient (a homogeneous region) the normal-based
//     styles (Cartoon, EdgeEnhancement, SilhouetteEnhancement, Shaded,
//     ToneMapped) pass the colour and opacity through unchanged.
//   * OpacityMapVolumeStyle with a NULL transferFunction keeps the voxel
//     colour and takes the opacity from the 256-entry alpha ramp, which is
//     the scalar value itself.
//   * Lighting (Shaded, ToneMapped) is evaluated in the volume's local frame
//     (§41.2.1 defines V there); light falloff (attenuation, radius, spot)
//     uses the world position through VolumeTraceOptions::world. Fog is the
//     renderer's (f0 = 1 here).
//   * Shaded shadows attenuate each light by the opacity of the voxels
//     between the sample and the light, taken through the first enabled
//     OpacityMapVolumeStyle of the style chain (the default ramp when there
//     is none). The node has no Henyey-Greenstein asymmetry parameter, so
//     that phase function is the isotropic one and both phaseFunction values
//     give the same result.
//   * IsoSurfaceVolumeData without render styles draws its surfaces in the
//     voxel colour, opaque. A surface is drawn where the scalar crosses an
//     iso value and the gradient magnitude exceeds surfaceTolerance.
//   * SegmentedVolumeData reads the segment id as the first component of
//     segmentIdentifiers (0-255) at the nearest texel; when that texture's
//     size differs from the voxels' it is ignored and every voxel is segment
//     0. A segment whose style is a ProjectionVolumeStyle is projected over
//     its own voxels and composited behind the other segments.
#ifndef X3D_RUNTIME_EXTRACT_VOLUME_TRACE_HPP
#define X3D_RUNTIME_EXTRACT_VOLUME_TRACE_HPP

#include "Mat4.hpp"
#include "RenderItem.hpp"
#include "Texture3D.hpp"
#include "Volume.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <vector>

namespace x3d::runtime::extract {

/// A VolumeDesc with every texture decoded. `textures[i]` is the volume of
/// VolumeDesc::textures[i] (nullopt while it is not decoded).
struct PreparedVolume {
  const VolumeDesc *desc = nullptr;
  std::vector<std::optional<Volume3D>> textures;
  const Volume3D *texture(int i) const {
    if (i < 0 || static_cast<std::size_t>(i) >= textures.size() || !textures[i] ||
        textures[i]->empty())
      return nullptr;
    return &*textures[i];
  }
  /// Normal and gradient sources require RGB (§41.2.2.2.2).
  const Volume3D *vectorTexture(int i) const {
    const Volume3D *v = texture(i);
    return v && v->components >= 3 ? v : nullptr;
  }
  /// Whether the voxels are decoded (nothing is drawn until they are).
  bool ready() const { return desc && texture(desc->voxels) != nullptr; }
};

inline PreparedVolume prepareVolume(const VolumeDesc &desc) {
  PreparedVolume p;
  p.desc = &desc;
  for (const TextureRef &ref : desc.textures) {
    if (ref.source == TextureRef::Source::Tex3D) {
      p.textures.push_back(volumeOf(ref));
      continue;
    }
    std::optional<Volume3D> v;
    if (auto px = detail_texture3d::sliceOf(ref)) {
      Volume3D one;
      one.width = px->width;
      one.height = px->height;
      one.depth = 1;
      one.components = px->components;
      one.rgba = std::move(px->rgba);
      v = std::move(one);
    }
    p.textures.push_back(std::move(v));
  }
  return p;
}

struct VolumeTraceOptions {
  /// Sample spacing as a multiple of the smallest voxel spacing.
  float stepScale = 1.0f;
  /// The volume's local-to-world frame (light falloff is evaluated in world).
  Mat4 world = Mat4::identity();
  /// The lights that reach the volume (RenderItem::lights resolved).
  std::vector<LightDesc> lights;
};

/// (s, t, r) of the volume-local point `p`.
inline x3d::core::SFVec3f volumeTexCoord(const VolumeDesc &d, const x3d::core::SFVec3f &p) {
  auto axis = [](float v, float dim) { return dim != 0.0f ? v / dim + 0.5f : 0.5f; };
  return {axis(p.x, d.dimensions.x), axis(p.y, d.dimensions.y), axis(p.z, d.dimensions.z)};
}

namespace detail_volume_trace {

using x3d::core::SFColorRGBA;
using x3d::core::SFVec3f;

inline SFVec3f add(SFVec3f a, SFVec3f b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline SFVec3f sub(SFVec3f a, SFVec3f b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline SFVec3f mul(SFVec3f a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(SFVec3f a, SFVec3f b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(SFVec3f a) { return std::sqrt(dot(a, a)); }
inline SFVec3f normalize(SFVec3f a) {
  const float l = length(a);
  return l > 0 ? mul(a, 1.0f / l) : SFVec3f{0, 0, 0};
}
inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

struct Rgba {
  float r = 0, g = 0, b = 0, a = 0;
};

inline Rgba sample(const Volume3D &v, const SFVec3f &stp) {
  const auto s = sampleVolume(v, stp.x, stp.y, stp.z, false, false, false, true);
  return {s[0], s[1], s[2], s[3]};
}

// RGB <-> HSV, hue in [0, 1).
inline std::array<float, 3> toHsv(float r, float g, float b) {
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
  float h = 0;
  if (d > 0) {
    if (mx == r) h = std::fmod((g - b) / d, 6.0f);
    else if (mx == g) h = (b - r) / d + 2;
    else h = (r - g) / d + 4;
    h /= 6;
    if (h < 0) h += 1;
  }
  return {h, mx > 0 ? d / mx : 0.0f, mx};
}
inline std::array<float, 3> fromHsv(float h, float s, float v) {
  const float c = v * s, hp = h * 6, x = c * (1 - std::fabs(std::fmod(hp, 2.0f) - 1));
  float r = 0, g = 0, b = 0;
  if (hp < 1) { r = c; g = x; }
  else if (hp < 2) { r = x; g = c; }
  else if (hp < 3) { g = c; b = x; }
  else if (hp < 4) { g = x; b = c; }
  else if (hp < 5) { r = x; b = c; }
  else { r = c; b = x; }
  const float m = v - c;
  return {r + m, g + m, b + m};
}

/// §41.4.5: interpolate from parallelColor (w = 0) to orthogonalColor (w = 1)
/// in HSV (hue along the shorter arc; an unsaturated end takes the other's
/// hue), alpha linearly.
inline Rgba cartoonMix(const SFColorRGBA &par, const SFColorRGBA &orth, float w) {
  auto a = toHsv(par.r, par.g, par.b), b = toHsv(orth.r, orth.g, orth.b);
  if (a[1] == 0) a[0] = b[0];
  if (b[1] == 0) b[0] = a[0];
  float dh = b[0] - a[0];
  if (dh > 0.5f) dh -= 1;
  if (dh < -0.5f) dh += 1;
  float h = a[0] + w * dh;
  if (h < 0) h += 1;
  if (h >= 1) h -= 1;
  const auto rgb = fromHsv(h, a[1] + w * (b[1] - a[1]), a[2] + w * (b[2] - a[2]));
  return {rgb[0], rgb[1], rgb[2], par.a + w * (orth.a - par.a)};
}

class Tracer {
public:
  Tracer(const PreparedVolume &p, const VolumeTraceOptions &o)
      : p_(p), d_(*p.desc), opt_(o), voxels_(p.texture(p.desc->voxels)) {
    if (voxels_) {
      spacing_ = {d_.dimensions.x / static_cast<float>(voxels_->width),
                  d_.dimensions.y / static_cast<float>(voxels_->height),
                  d_.dimensions.z / static_cast<float>(voxels_->depth)};
      refStep_ = std::max(1e-6f, std::min({std::fabs(spacing_.x), std::fabs(spacing_.y),
                                           std::fabs(spacing_.z)}));
      step_ = refStep_ * std::max(0.05f, opt_.stepScale);
      inverse_ = opt_.world.tryInverse().value_or(Mat4::identity());
    }
  }

  SFColorRGBA trace(const SFVec3f &origin, const SFVec3f &direction, float tMax) {
    if (!voxels_) return {0, 0, 0, 0};
    dir_ = normalize(direction);
    origin_ = origin;
    // Parameterise by distance along the unit direction.
    const float scale = length(direction);
    const float limit = scale > 0 ? tMax * scale : tMax;
    float t0 = 0, t1 = 0;
    if (!rayBox(origin, dir_, t0, t1)) return {0, 0, 0, 0};
    t0 = std::max(t0, 0.0f);
    t1 = std::min(t1, limit);
    if (t1 <= t0) return {0, 0, 0, 0};
    view_ = mul(dir_, -1.0f);
    switch (d_.kind) {
    case VolumeDesc::Kind::Volume: {
      if (!d_.styles.empty() && d_.styles.front().kind == VolumeStyle::Kind::Projection &&
          d_.styles.front().enabled)
        return project(d_.styles.front(), t0, t1, -1);
      return composite(t0, t1);
    }
    case VolumeDesc::Kind::Segmented: return composite(t0, t1);
    case VolumeDesc::Kind::IsoSurface: return isoSurfaces(t0, t1);
    }
    return {0, 0, 0, 0};
  }

  // Ray / box [-dim/2, dim/2] slab test.
  bool rayBox(const SFVec3f &o, const SFVec3f &dir, float &t0, float &t1) const {
    t0 = -1e30f;
    t1 = 1e30f;
    const float lo[3] = {-d_.dimensions.x / 2, -d_.dimensions.y / 2, -d_.dimensions.z / 2};
    const float oo[3] = {o.x, o.y, o.z}, dd[3] = {dir.x, dir.y, dir.z};
    for (int a = 0; a < 3; ++a) {
      if (std::fabs(dd[a]) < 1e-12f) {
        if (oo[a] < lo[a] || oo[a] > -lo[a]) return false;
        continue;
      }
      float ta = (lo[a] - oo[a]) / dd[a], tb = (-lo[a] - oo[a]) / dd[a];
      if (ta > tb) std::swap(ta, tb);
      t0 = std::max(t0, ta);
      t1 = std::min(t1, tb);
    }
    return t1 > t0;
  }

private:
  struct Point {
    SFVec3f p;   // local
    SFVec3f stp; // texture coordinate
    Rgba voxel;
  };

  Point at(float t) const {
    Point pt;
    pt.p = add(origin_, mul(dir_, t));
    pt.stp = volumeTexCoord(d_, pt.p);
    pt.voxel = sample(*voxels_, pt.stp);
    return pt;
  }

  float scalar(const SFVec3f &stp) const { return sample(*voxels_, stp).r; }

  // Central-difference gradient of the scalar, per voxel step, in local axes.
  SFVec3f gradient(const SFVec3f &stp) const {
    if (const Volume3D *g = p_.vectorTexture(d_.gradients)) {
      const Rgba v = sample(*g, stp);
      return {v.r * 2 - 1, v.g * 2 - 1, v.b * 2 - 1};
    }
    const float ds = 1.0f / static_cast<float>(voxels_->width);
    const float dt = 1.0f / static_cast<float>(voxels_->height);
    const float dr = 1.0f / static_cast<float>(voxels_->depth);
    return {(scalar({stp.x + ds, stp.y, stp.z}) - scalar({stp.x - ds, stp.y, stp.z})) * 0.5f,
            (scalar({stp.x, stp.y + dt, stp.z}) - scalar({stp.x, stp.y - dt, stp.z})) * 0.5f,
            (scalar({stp.x, stp.y, stp.z + dr}) - scalar({stp.x, stp.y, stp.z - dr})) * 0.5f};
  }

  // The style's normal at `pt`, or the zero vector where there is none.
  SFVec3f normal(const VolumeStyle &s, const Point &pt) const {
    if (const Volume3D *n = p_.vectorTexture(s.surfaceNormals)) {
      const Rgba v = sample(*n, pt.stp);
      return normalize({v.r * 2 - 1, v.g * 2 - 1, v.b * 2 - 1});
    }
    const SFVec3f g = gradient(pt.stp);
    if (length(g) < 1e-6f) return {0, 0, 0};
    // Per-voxel differences to local-space gradient direction.
    return mul(normalize({g.x / spacing_.x, g.y / spacing_.y, g.z / spacing_.z}), -1.0f);
  }

  // Direction from local point `p` toward light `L` (local frame), unit.
  SFVec3f toLight(const LightDesc &L, const SFVec3f &p) const {
    if (L.type == LightDesc::Type::Directional)
      return normalize(inverse_.transformDirection(mul(L.worldDirection, -1.0f)));
    return normalize(sub(inverse_.transformPoint(L.worldLocation), p));
  }

  float lightDistance(const LightDesc &L, const SFVec3f &p) const {
    if (L.type == LightDesc::Type::Directional) return 1e30f;
    return length(sub(inverse_.transformPoint(L.worldLocation), p));
  }

  // The (C, O) of a voxel through the default OpacityMap.
  static void defaultOpacityMap(const Rgba &voxel, Rgba &c) {
    c.r = voxel.r;
    c.g = voxel.g;
    c.b = voxel.b;
    c.a = voxel.r;
  }

  void opacityMap(const VolumeStyle &s, const Rgba &voxel, Rgba &c) const {
    const Volume3D *tf = p_.texture(s.transferFunction);
    if (!tf) {
      // The alpha ramp: opacity is the scalar (first component) value.
      c.a = voxel.r;
      return;
    }
    // Voxel components index S, T, R in order; missing ones are 0.
    float comp[4] = {voxel.r, 0, 0, 0};
    switch (voxels_->components) {
    case 2: comp[1] = voxel.a; break;
    case 3: comp[1] = voxel.g; comp[2] = voxel.b; break;
    case 4: comp[1] = voxel.g; comp[2] = voxel.b; break;
    default: break;
    }
    const float r = tf->depth > 1 ? comp[2] : 0.5f;
    const float t = tf->height > 1 ? comp[1] : 0.5f;
    c = sample(*tf, {comp[0], t, r});
  }

  // The opacity used to attenuate shadow rays: the first enabled OpacityMap
  // of the chain, else the default ramp.
  const VolumeStyle *densityStyle(const VolumeStyle *s) const {
    if (!s || !s->enabled) return nullptr;
    if (s->kind == VolumeStyle::Kind::OpacityMap) return s;
    if (s->kind == VolumeStyle::Kind::Composed)
      for (const VolumeStyle &c : s->styles)
        if (const VolumeStyle *f = densityStyle(&c)) return f;
    return nullptr;
  }

  float shadowTransmittance(const LightDesc &L, const SFVec3f &p) const {
    const SFVec3f l = toLight(L, p);
    float t0 = 0, t1 = 0;
    if (!rayBox(p, l, t0, t1)) return 1.0f;
    t1 = std::min(t1, lightDistance(L, p));
    const March m = march(0, t1, step_ * 2);
    float trans = 1.0f;
    for (int i = 1; i < m.count && trans > 0.005f; ++i) {
      const float t = static_cast<float>(i) * m.step;
      const SFVec3f q = add(p, mul(l, t));
      const SFVec3f stp = volumeTexCoord(d_, q);
      const Rgba voxel = sample(*voxels_, stp);
      Rgba c = voxel;
      if (density_) opacityMap(*density_, voxel, c);
      else defaultOpacityMap(voxel, c);
      trans *= std::pow(1.0f - clamp01(c.a), m.step / refStep_);
    }
    return trans;
  }

  float weight(VolumeStyle::WeightFunction f, float constant, int table, float o1,
               float o2) const {
    using W = VolumeStyle::WeightFunction;
    switch (f) {
    case W::Constant: return constant;
    case W::Alpha1: return o1;
    case W::Alpha2: return o2;
    case W::OneMinusAlpha1: return 1 - o1;
    case W::OneMinusAlpha2: return 1 - o2;
    case W::Table:
      if (const Volume3D *tf = p_.texture(table)) return sample(*tf, {o1, o2, 0.5f}).r;
      return o1;
    }
    return constant;
  }

  // §41.4.4–§41.4.13: apply style `s` to (C, O) at `pt`.
  void apply(const VolumeStyle &s, const Point &pt, Rgba &c) const {
    if (!s.enabled) return;
    using K = VolumeStyle::Kind;
    switch (s.kind) {
    case K::OpacityMap: opacityMap(s, pt.voxel, c); return;
    case K::Composed:
      for (const VolumeStyle &child : s.styles) apply(child, pt, c);
      return;
    case K::BoundaryEnhancement: {
      // |∇f| from forward differences to the next voxel on each axis.
      const SFVec3f stp = pt.stp;
      const float f = scalar(stp);
      const SFVec3f g{scalar({stp.x + 1.0f / voxels_->width, stp.y, stp.z}) - f,
                      scalar({stp.x, stp.y + 1.0f / voxels_->height, stp.z}) - f,
                      scalar({stp.x, stp.y, stp.z + 1.0f / voxels_->depth}) - f};
      c.a = c.a * (s.retainedOpacity + s.boundaryOpacity * std::pow(length(g), s.opacityFactor));
      return;
    }
    case K::Projection: return; // whole-ray style, handled by project()
    case K::Blended: {
      const Volume3D *v2 = p_.texture(s.voxels);
      if (!v2) return;
      const Rgba voxel2 = sample(*v2, pt.stp);
      Rgba b = voxel2;
      if (!s.styles.empty() && s.styles.front().enabled) {
        Point pt2 = pt;
        pt2.voxel = voxel2;
        apply(s.styles.front(), pt2, b);
      } else {
        defaultOpacityMap(voxel2, b);
      }
      const float w1 = weight(s.weightFunction1, s.weightConstant1, s.weightTransferFunction1, c.a, b.a);
      const float w2 = weight(s.weightFunction2, s.weightConstant2, s.weightTransferFunction2, c.a, b.a);
      c = {clamp01(c.r * w1 + b.r * w2), clamp01(c.g * w1 + b.g * w2),
           clamp01(c.b * w1 + b.b * w2), clamp01(c.a * w1 + b.a * w2)};
      return;
    }
    default: break;
    }
    if (s.kind == K::Shaded && !s.lighting) {
      // Cg = CD (the material's diffuse colour, else the voxel colour).
      if (s.material) {
        c.r = s.material->diffuseColor.r;
        c.g = s.material->diffuseColor.g;
        c.b = s.material->diffuseColor.b;
        c.a *= 1 - s.material->transparency;
      }
      return;
    }
    // Normal-based styles.
    const SFVec3f n = normal(s, pt);
    if (length(n) == 0) return;
    const float nv = dot(n, view_);
    switch (s.kind) {
    case K::Cartoon: {
      if (nv < 0) { // back face: not rendered
        c.a = 0;
        return;
      }
      const float theta = std::acos(std::min(1.0f, nv));
      const float halfPi = 1.5707963f;
      const int steps = std::max(1, s.colorSteps);
      Rgba col;
      if (steps == 1) {
        col = {s.orthogonalColor.r, s.orthogonalColor.g, s.orthogonalColor.b, s.orthogonalColor.a};
      } else {
        const int i = std::min(steps - 1, static_cast<int>(theta / halfPi * steps));
        const float w = i == 0           ? 1.0f
                        : i == steps - 1 ? 0.0f
                                         : 1.0f - (static_cast<float>(i) + 0.5f) / steps;
        col = cartoonMix(s.parallelColor, s.orthogonalColor, w);
      }
      c.r = col.r;
      c.g = col.g;
      c.b = col.b;
      return;
    }
    case K::EdgeEnhancement: {
      const float a = std::fabs(nv);
      if (a >= std::cos(s.gradientThreshold)) return;
      c.r = c.r * a + s.edgeColor.r * (1 - a);
      c.g = c.g * a + s.edgeColor.g * (1 - a);
      c.b = c.b * a + s.edgeColor.b * (1 - a);
      return;
    }
    case K::SilhouetteEnhancement:
      c.a = c.a * (s.silhouetteRetainedOpacity +
                   s.silhouetteBoundaryOpacity *
                       std::pow(1 - std::fabs(nv), s.silhouetteSharpness));
      return;
    case K::ToneMapped: {
      float r = 0, g = 0, b = 0;
      for (const LightDesc &L : opt_.lights) {
        const float cc = (1 + dot(toLight(L, pt.p), n)) / 2;
        r += cc * s.warmColor.r + (1 - cc) * s.coolColor.r;
        g += cc * s.warmColor.g + (1 - cc) * s.coolColor.g;
        b += cc * s.warmColor.b + (1 - cc) * s.coolColor.b;
      }
      c.r = clamp01(r);
      c.g = clamp01(g);
      c.b = clamp01(b);
      return;
    }
    case K::Shaded: {
      const float om = s.material ? 1 - s.material->transparency : 1.0f;
      const SFVec3f cd = s.material ? SFVec3f{s.material->diffuseColor.r, s.material->diffuseColor.g,
                                              s.material->diffuseColor.b}
                                    : SFVec3f{c.r, c.g, c.b};
      const SFVec3f cs = s.material ? SFVec3f{s.material->specularColor.r, s.material->specularColor.g,
                                              s.material->specularColor.b}
                                    : SFVec3f{0, 0, 0};
      const SFVec3f ce = s.material ? SFVec3f{s.material->emissiveColor.r, s.material->emissiveColor.g,
                                              s.material->emissiveColor.b}
                                    : SFVec3f{0, 0, 0};
      const float ca = s.material ? s.material->ambientIntensity : 0.0f;
      const float shin = s.material ? s.material->shininess * 128 : 0.0f;
      SFVec3f sum = ce;
      const SFVec3f world = opt_.world.transformPoint(pt.p);
      for (const LightDesc &L : opt_.lights) {
        const float fall = lightFalloff(L, world);
        if (fall <= 0) continue;
        const SFVec3f l = toLight(L, pt.p);
        const SFVec3f h = normalize(add(l, view_));
        const SFVec3f col{L.color.r, L.color.g, L.color.b};
        const float ndl = std::max(0.0f, dot(n, l));
        const float ndh = std::max(0.0f, dot(n, h));
        const float spec = (cs.x + cs.y + cs.z) > 0 ? std::pow(ndh, shin) : 0.0f;
        const float shadow = s.shadows ? shadowTransmittance(L, pt.p) : 1.0f;
        const SFVec3f amb{L.ambientIntensity * col.x * cd.x * ca, L.ambientIntensity * col.y * cd.y * ca,
                          L.ambientIntensity * col.z * cd.z * ca};
        const SFVec3f lit{L.intensity * col.x * (cd.x * ndl + cs.x * spec),
                          L.intensity * col.y * (cd.y * ndl + cs.y * spec),
                          L.intensity * col.z * (cd.z * ndl + cs.z * spec)};
        sum = add(sum, mul(add(amb, mul(lit, shadow)), fall));
      }
      c.r = clamp01(sum.x);
      c.g = clamp01(sum.y);
      c.b = clamp01(sum.z);
      c.a *= om;
      return;
    }
    default: return;
    }
  }

  static void over(Rgba &acc, const Rgba &c, float alpha) {
    const float w = (1 - acc.a) * clamp01(alpha);
    acc.r += w * c.r;
    acc.g += w * c.g;
    acc.b += w * c.b;
    acc.a += w;
  }

  static SFColorRGBA finish(const Rgba &acc) {
    if (acc.a <= 0) return {0, 0, 0, 0};
    return {clamp01(acc.r / acc.a), clamp01(acc.g / acc.a), clamp01(acc.b / acc.a), clamp01(acc.a)};
  }

  int segmentAt(const SFVec3f &stp) const {
    const Volume3D *ids = p_.texture(d_.segmentIdentifiers);
    if (!ids || ids->width != voxels_->width || ids->height != voxels_->height ||
        ids->depth != voxels_->depth)
      return 0;
    const auto v = sampleVolume(*ids, stp.x, stp.y, stp.z, false, false, false, false);
    return static_cast<int>(std::lround(v[0] * 255.0f));
  }

  struct Projected {
    float best = 0, alpha = 1, sum = 0, alphaSum = 0;
    int count = 0;
    bool found = false, settled = false;
  };

  void projectSample(const VolumeStyle &s, Projected &pr, const Rgba &voxel) const {
    const float I = (voxel.r + voxel.g + voxel.b) / 3;
    const bool hasAlpha = voxels_->components == 2 || voxels_->components == 4;
    const float a = hasAlpha ? voxel.a : 1.0f;
    ++pr.count;
    pr.sum += I;
    pr.alphaSum += a;
    if (pr.settled) return;
    using P = VolumeStyle::ProjectionType;
    const bool isMax = s.projectionType == P::Max;
    if (s.projectionType == P::Average) return;
    const float thr = s.intensityThreshold;
    const bool better = !pr.found || (isMax ? I > pr.best : I < pr.best);
    if (thr > 0) {
      // LMIP: once past the threshold, the first local extremum.
      const bool past = isMax ? pr.best > thr : pr.best < thr;
      if (pr.found && past && !better) {
        pr.settled = true;
        return;
      }
    }
    if (better) {
      pr.best = I;
      pr.alpha = a;
      pr.found = true;
    }
  }

  static Rgba projectResult(const VolumeStyle &s, const Projected &pr) {
    if (pr.count == 0) return {0, 0, 0, 0};
    if (s.projectionType == VolumeStyle::ProjectionType::Average) {
      const float I = pr.sum / pr.count;
      return {I, I, I, pr.alphaSum / pr.count};
    }
    return {pr.best, pr.best, pr.best, pr.alpha};
  }

  SFColorRGBA project(const VolumeStyle &s, float t0, float t1, int /*segment*/) const {
    Projected pr;
    const March m = march(t0, t1, step_);
    for (int i = 0; i < m.count && m.at(t0, i + 0.5f) < t1; ++i)
      projectSample(s, pr, at(m.at(t0, i + 0.5f)).voxel);
    const Rgba r = projectResult(s, pr);
    return {clamp01(r.r), clamp01(r.g), clamp01(r.b), clamp01(r.a)};
  }

  SFColorRGBA composite(float t0, float t1) {
    Rgba acc;
    std::map<int, Projected> projected; // segment id -> projection (Segmented)
    static const VolumeStyle kDefault{};
    const bool segmented = d_.kind == VolumeDesc::Kind::Segmented;
    const March m = march(t0, t1, step_);
    for (int i = 0; i < m.count && m.at(t0, i + 0.5f) < t1 && acc.a < 0.995f; ++i) {
      const Point pt = at(m.at(t0, i + 0.5f));
      const VolumeStyle *style = d_.styles.empty() ? &kDefault : &d_.styles.front();
      if (segmented) {
        const int id = segmentAt(pt.stp);
        if (!d_.segmentOn(id)) continue;
        style = d_.segmentStyle(id);
        if (!style) style = &kDefault;
        if (style->kind == VolumeStyle::Kind::Projection && style->enabled) {
          projectSample(*style, projected[id], pt.voxel);
          continue;
        }
      }
      density_ = densityStyle(style);
      Rgba c = pt.voxel;
      apply(style->enabled ? *style : kDefault, pt, c); // a disabled style is absent
      over(acc, c, 1.0f - std::pow(1.0f - clamp01(c.a), m.step / refStep_));
    }
    for (const auto &[id, pr] : projected) {
      const Rgba r = projectResult(*d_.segmentStyle(id), pr);
      over(acc, r, r.a);
    }
    return finish(acc);
  }

  SFColorRGBA isoSurfaces(float t0, float t1) {
    const std::vector<float> values = d_.isoValues();
    if (values.empty()) return {0, 0, 0, 0};
    Rgba acc;
    float prevT = t0;
    float prev = scalar(volumeTexCoord(d_, add(origin_, mul(dir_, t0))));
    struct Crossing {
      float t;
      float value;
    };
    std::vector<Crossing> hits;
    const March m = march(t0, t1, step_);
    for (int i = 1; i <= std::max(1, m.count) && acc.a < 0.995f; ++i) {
      const float tc = std::min(m.at(t0, static_cast<float>(i)), t1);
      const float cur = scalar(volumeTexCoord(d_, add(origin_, mul(dir_, tc))));
      hits.clear();
      for (float v : values)
        if ((prev < v && cur >= v) || (prev > v && cur <= v))
          hits.push_back({prevT + (v - prev) / (cur - prev) * (tc - prevT), v});
      std::sort(hits.begin(), hits.end(), [](const Crossing &a, const Crossing &b) { return a.t < b.t; });
      for (const Crossing &h : hits) {
        Point pt = at(h.t);
        const SFVec3f g = gradient(pt.stp);
        if (!(length(g) > d_.surfaceTolerance)) continue;
        pt.voxel.a = 1.0f; // Ov = 1 on an iso-surface
        Rgba c = pt.voxel;
        if (const VolumeStyle *s = d_.isoStyleFor(h.value)) {
          density_ = densityStyle(s);
          apply(*s, pt, c);
        }
        over(acc, c, c.a);
      }
      prev = cur;
      prevT = tc;
      if (tc >= t1) break;
    }
    return finish(acc);
  }

  const PreparedVolume &p_;
  const VolumeDesc &d_;
  const VolumeTraceOptions &opt_;
  const Volume3D *voxels_;
  SFVec3f spacing_{1, 1, 1};
  float refStep_ = 1, step_ = 1;

  // A ray segment's sample spacing and count. The volume's dimensions and
  // voxel counts are untrusted: a step below the float spacing of t would
  // never advance, and a huge extent would sample without bound. Index the
  // samples instead of accumulating t, and widen the step so a segment takes
  // at most kMaxRaySamples samples.
  static constexpr int kMaxRaySamples = 1 << 16;
  struct March {
    float step = 1;
    int count = 0;
    float at(float t0, float i) const { return t0 + i * step; }
  };
  static March march(float t0, float t1, float step) {
    March m;
    const float span = t1 - t0;
    if (!(span > 0) || !std::isfinite(span) || !(step > 0) || !std::isfinite(step)) return m;
    const float n = std::ceil(span / step);
    if (!(n <= static_cast<float>(kMaxRaySamples))) {
      m.step = span / static_cast<float>(kMaxRaySamples);
      m.count = kMaxRaySamples;
    } else {
      m.step = step;
      m.count = static_cast<int>(n);
    }
    return m;
  }
  Mat4 inverse_ = Mat4::identity();
  SFVec3f origin_{0, 0, 0}, dir_{0, 0, -1}, view_{0, 0, 1};
  const VolumeStyle *density_ = nullptr;
};

} // namespace detail_volume_trace

/// Cast the volume-local ray `origin + t * direction` (t in [0, tMax]) through
/// the volume and return its composited colour with straight alpha. Nothing
/// is drawn (alpha 0) until the voxels are decoded and the volume style is enabled.
inline x3d::core::SFColorRGBA traceVolume(const PreparedVolume &volume,
                                          const x3d::core::SFVec3f &origin,
                                          const x3d::core::SFVec3f &direction,
                                          const VolumeTraceOptions &options = {},
                                          float tMax = 1e30f) {
  if (!volume.ready() || !volume.desc->volumeStyleEnabled()) return {0, 0, 0, 0};
  detail_volume_trace::Tracer tracer(volume, options);
  return tracer.trace(origin, direction, tMax);
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_VOLUME_TRACE_HPP
