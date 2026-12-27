// Rasterizer.hpp — the headless CPU triangle rasterizer.
//
// Pipeline (ADR-0119):
//   1. Project positions and test screen winding for unclipped triangles.
//   2. Transform eye positions and normals and copy varyings.
//   3. Clip against 0 <= z <= w before dividing by w. The camera near
//      plane is z = w. Light views retain ADR-0113's forward depth.
//   4. Test the winding of each triangle in the clipped fan.
//   5. Scan-convert in 2x2 QUADS so screen-space derivatives dFdx/dFdy are
//      available to the fragment shader (needed for the normal-map TBN) — the
//      same "helper invocation" model a real GPU uses. Perspective-correct
//      barycentric interpolation of every varying; z-buffer test.
//
// The fragment shader is any callable (FragmentInput)->optional color; returning
// `false` is a GLSL `discard`. This is what MaterialShader.hpp (the Phong/PBR/
// Unlit ports) and GlslInterpreter.hpp (author ComposedShader) both plug into.
//
// Out-of-SDK consumer code. namespace x3d::cpuraster.
#ifndef X3D_CPURASTER_RASTERIZER_HPP
#define X3D_CPURASTER_RASTERIZER_HPP

#include "../../LinePattern.hpp"
#include "Framebuffer.hpp"
#include "RenderItem.hpp"
#include "glsl.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include "../../UvFrame.hpp"
#include <optional>
#include <vector>

namespace x3d::cpuraster {

// Per-fragment inputs handed to a fragment shader — the eye-space varyings the
// PoC GLSL `in` block carries, plus screen-space derivatives and gl_FrontFacing.
struct FragmentInput {
  const normalmap::Frame *uvFrame=nullptr;
  glsl::vec3 posLocal{0, 0, 0}, normalLocal{0, 0, 1};
  glsl::vec3 posEye{0, 0, 0};   // vPosEye
  glsl::vec3 normalEye{0, 0, 1}; // vNormalEye (not yet normalized, like GLSL)
  glsl::vec4 color{1, 1, 1, 1};  // vColor (per-vertex Color)
  float fogDepth = -1.0f;        // §24.4.3 FogCoordinate depth; < 0 = none.
  std::vector<glsl::vec2> texcoordSets, dTexSetsDx, dTexSetsDy;
  glsl::vec3 dPosLocalDx{}, dPosLocalDy{}, dNormalEyeDx{}, dNormalEyeDy{},
      dNormalLocalDx{}, dNormalLocalDy{};
  glsl::vec2 texcoord{0, 0};     // vTexCoord
  glsl::vec3 texcoord3{0, 0, 0}; // §33 3D texture coordinate
  glsl::vec3 dPosEyeDx{0, 0, 0}, dPosEyeDy{0, 0, 0}; // dFdx/dFdy(vPosEye)
  glsl::vec2 dTexDx{0, 0}, dTexDy{0, 0};             // dFdx/dFdy(vTexCoord)
  bool frontFacing = true;       // gl_FrontFacing
  bool pointSprite = false;      // texcoord addresses the point footprint
  bool hatch = false;            // FillProperties overlay at this window pixel
  // Eye-to-world direction transform of the draw: the rotation of the
  // inverse view matrix (§34 cube maps are fixed to the world axes, ADR-0108).
  // Null for lines, points and direct shader calls (treated as identity).
  const glsl::mat3 *eyeToWorld = nullptr;
  // The mesh carries authored TextureCoordinate3D/4D coordinates in texcoord3
  // (a cube map without a generator is then indexed by them).
  bool texcoord3Authored = false;
  bool texcoord3BoxDefault = true;
  std::vector<std::optional<glsl::vec3>> texcoordSets3;
};

// Returns false to DISCARD the fragment; otherwise writes `out` (final color,
// already gamma-encoded by the shader as in GL).
using FragmentShader = std::function<bool(const FragmentInput &, glsl::vec4 &)>;

// One vertex of input geometry, in the geometry's local frame (MeshData order).
struct Vertex {
  glsl::vec3 pos{0, 0, 0};
  glsl::vec3 normal{0, 1, 0};
  glsl::vec4 color{1, 1, 1, 1};
  glsl::vec2 texcoord{0, 0};
  glsl::vec3 texcoord3{0, 0, 0}; // §33 3D texture coordinate.
  std::vector<glsl::vec2> texcoordSets{};
  float fogDepth = -1.0f; // §24.4.3 FogCoordinate depth; < 0 = none.
  std::vector<std::optional<glsl::vec3>> texcoordSets3{};
  // MeshData::texcoordWeights and texcoordSetWeights (empty: all 1).
  float texcoordWeight = 1.0f;
  std::vector<float> texcoordSetWeights{};
};

enum class BlendMode { Opaque, Blend, ShadowDepth };

namespace raster_detail {

inline float clipSide(bool shadow) { return shadow ? 1.0f : 2048.0f; }

inline bool inside(const glsl::vec4 &c, float side) {
  return c.w > 0 && c.z >= 0 && c.z <= c.w &&
         std::abs(c.x) <= side * c.w && std::abs(c.y) <= side * c.w;
}

// Clip -> screen (origin bottom-left). Return 1/w for interpolation.
inline float toScreen(const glsl::vec4 &clip, const runtime::extract::ViewportRegion &region,
                      float &sx, float &sy, float &sz) {
  const float invw = 1.0f / clip.w;
  const float nx = clip.x * invw, ny = clip.y * invw, nz = clip.z * invw;
  sx = region.x + (nx * 0.5f + 0.5f) * region.width;
  sy = region.y + (ny * 0.5f + 0.5f) * region.height;
  sz = nz;
  return invw;
}

struct ScreenTriangle {
  float x[3], y[3], z[3], invw[3], area2;
  bool frontFacing;

  bool setup(const glsl::vec4 &a, const glsl::vec4 &b, const glsl::vec4 &c,
             const runtime::extract::ViewportRegion &region, bool ccw, bool solid) {
    const glsl::vec4 *v[3] = {&a, &b, &c};
    for (int k = 0; k < 3; ++k)
      invw[k] = toScreen(*v[k], region, x[k], y[k], z[k]);
    // Use the unsnapped screen coordinates for both facing and interpolation.
    area2 = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (std::fabs(area2) < 1e-9f) return false;
    frontFacing = (area2 > 0.0f) == ccw;
    return !solid || frontFacing;
  }
};

} // namespace raster_detail

class Rasterizer {
public:
  explicit Rasterizer(Framebuffer &fb)
      : Rasterizer(fb, {0, 0, fb.width(), fb.height()}) {}
  Rasterizer(Framebuffer &fb, runtime::extract::ViewportRegion region)
      : fb_(fb), region_(region), scissor_(region) {}
  // Draws only inside `scissor` as well as the viewport region (§36.4.3 layout
  // clipping); the projection still maps onto the region.
  Rasterizer(Framebuffer &fb, runtime::extract::ViewportRegion region,
             runtime::extract::ViewportRegion scissor)
      : fb_(fb), region_(region), scissor_(runtime::extract::intersect(region, scissor)) {}

  // Whether the next draws' Vertex::texcoord3 are authored TextureCoordinate3D
  // or TextureCoordinate4D coordinates (FragmentInput::texcoord3Authored).
  void setTexcoords3Authored(bool authored) { texcoords3Authored_ = authored; }
  void setTexcoords3BoxDefault(bool enabled) { texcoords3BoxDefault_ = enabled; }
  // Untextured built-in materials need neither local-space inputs nor
  // derivatives. Custom shaders receive all varyings by default.
  void setTextureInputs(bool enabled) { textureInputs_ = enabled; }

  std::function<normalmap::Frame(std::size_t)> uvFrame;
  // Draw an indexed triangle list. `verts` are local-frame; matrices place them.
  // ccw/solid come from MeshData; blend selects the opaque (depth-write) or the
  // transparency (source-over, no depth-write) path. ShadowDepth uses a
  // single-sample [0,1] depth target and only needs a shader for discard.
  void drawTriangles(const std::vector<Vertex> &verts,
                     const std::vector<std::uint32_t> &indices,
                     const glsl::mat4 &model, const glsl::mat4 &view,
                     const glsl::mat4 &proj, const glsl::mat3 &normalMat,
                     bool ccw, bool solid, BlendMode blend,
                     const FragmentShader &fs,
                     const runtime::extract::FillPropertiesDesc &fill = {},
                     const std::vector<glsl::vec4> &clipPlanesEye = {}) {
    const glsl::mat4 mv = view * model;
    const glsl::mat4 mvp = proj * mv;
    const runtime::Mat4 viewInverse = runtime::Mat4{view.m}.inverse();
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < 3; ++r)
        eyeToWorld_.m[c * 3 + r] = viewInverse.m[c * 4 + r];
    const auto &m = model.m;
    const float det = m[0] * (m[5] * m[10] - m[6] * m[9]) -
                      m[4] * (m[1] * m[10] - m[2] * m[9]) +
                      m[8] * (m[1] * m[6] - m[2] * m[5]);
    const bool frontCCW = ccw != (det < 0.0f);
    const auto raster = fb_.samples() == 1 ? &Rasterizer::rasterTriangle<1>
                                           : &Rasterizer::rasterTriangle<4>;
    // Keep off-screen edges intact on both sides of a shared diagonal,
    // even when only one triangle crosses near or far. The viewport clips
    // coverage. A guard band bounds 1/16-pixel edge products in int64 at
    // the maximum 16384-pixel image size. Shadow maps clip to the face.
    const float side = raster_detail::clipSide(blend == BlendMode::ShadowDepth);
    const auto inside = [side](const auto &c) { return raster_detail::inside(c, side); };
    std::array<ClipVertex, 3> tri;
    raster_detail::ScreenTriangle screen;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
      for (int k = 0; k < 3; ++k)
        tri[k].clip = mvp * glsl::vec4(verts[indices[i + k]].pos, 1.0f);

      // Only the original three positions are needed for the common case.
      // Clipping can change winding after rounding, so test the fan below.
      const bool unclipped = inside(tri[0].clip) && inside(tri[1].clip) && inside(tri[2].clip);
      if (unclipped && !screen.setup(tri[0].clip, tri[1].clip, tri[2].clip, region_, frontCCW, solid))
        continue;
      for (int k = 0; k < 3; ++k) {
        const Vertex &v = verts[indices[i + k]];
        ClipVertex &cv = tri[k];
        cv.posLocal = v.pos;
        cv.normalLocal = v.normal;
        cv.posEye = (mv * glsl::vec4(v.pos, 1.0f)).xyz();
        cv.normalEye = normalMat * v.normal;
        cv.color = v.color;
        cv.fogDepth = v.fogDepth;
        cv.texcoord = v.texcoord;
        cv.texcoord3 = v.texcoord3;
        cv.texcoordSets = v.texcoordSets;
        cv.texcoordSets3 = v.texcoordSets3;
        cv.texcoordWeight = v.texcoordWeight;
        cv.texcoordSetWeights = v.texcoordSetWeights;
      }
      normalmap::Frame basis;
      if (uvFrame) basis = uvFrame(i / 3);
      const auto *frame = uvFrame ? &basis : nullptr;
      // Keep the common unclipped case out of the polygon vector.
      if (unclipped) {
        (this->*raster)(frame, tri[0], tri[1], tri[2], screen, blend, fs, fill, clipPlanesEye);
        continue;
      }
      auto poly = clipFrustum(tri, side);
      for (std::size_t t = 0; t + 2 < poly.size(); ++t)
        if (screen.setup(poly[0].clip, poly[t + 1].clip, poly[t + 2].clip, region_, frontCCW, solid))
          (this->*raster)(frame, poly[0], poly[t + 1], poly[t + 2], screen,
                          blend, fs, fill, clipPlanesEye);
    }
  }

  // Whether linePattern draws the point `along` pixels from the line's start.
  static bool linetypeOn(int linetype, float along, float width) {
    const auto runs = examples::linePattern(linetype);
    if (runs.empty()) return true;
    const float unit = std::max(1.0f, width);
    float period = 0;
    for (const float run : runs) period += run * unit;
    float at = std::fmod(std::max(0.0f, along), period);
    for (std::size_t i = 0; i < runs.size(); ++i) {
      if (at < runs[i] * unit) return i % 2 == 0;
      at -= runs[i] * unit;
    }
    return true;
  }

  // LINES (GL_LINES: index pairs); an optional shader lights authored normals.
  // `lineWidth` (§12.4.6 LineProperties.linewidthScaleFactor) stamps a
  // width×width square at each pixel (>=1, default 1 = the historic 1px line).
  // `linetype` (§12.4.4) dashes the line; the pattern runs on across a
  // segment that starts where the previous one ended, as along a polyline.
  void drawLines(const std::vector<Vertex> &verts,
                 const std::vector<std::uint32_t> &indices,
                 const glsl::mat4 &model, const glsl::mat4 &view,
                 const glsl::mat4 &proj, glsl::vec4 baseColor, bool hasColors,
                 float lineWidth = 1.0f, const FragmentShader &fs = {},
                 int linetype = 1) {
    float along = 0;
    const glsl::mat4 mvp = proj * view * model;
    const glsl::mat4 mv = view * model;
    const glsl::mat3 normalMat = fs ? glsl::normalMatrix(runtime::Mat4{mv.m})
                                    : glsl::mat3::identity();
    for (std::size_t i = 0; i + 1 < indices.size(); i += 2) {
      if (i < 2 || indices[i] != indices[i - 1]) along = 0;
      const Vertex &a = verts[indices[i]];
      const Vertex &b = verts[indices[i + 1]];
      glsl::vec4 ca = mvp * glsl::vec4(a.pos, 1.0f);
      glsl::vec4 cb = mvp * glsl::vec4(b.pos, 1.0f);
      // Clip the segment before dividing by w. An endpoint behind the
      // camera can still connect to a visible portion inside this viewport.
      float enter = 0, leave = 1;
      for (int axis = 0; axis < 3; ++axis) {
        for (int sign : {-1, 1}) {
          const auto distance = [&](const glsl::vec4 &c) -> double {
            if (axis == 2 && sign == 1) return c.z;
            return static_cast<double>(c.w) + sign * c[axis];
          };
          const double da = distance(ca), db = distance(cb);
          if (da < 0 && db < 0) leave = -1;
          else if (da < 0) enter = std::max(enter, static_cast<float>(da / (da - db)));
          else if (db < 0) leave = std::min(leave, static_cast<float>(da / (da - db)));
        }
      }
      if (enter > leave) continue;
      const auto start = ca + (cb - ca) * enter, end = ca + (cb - ca) * leave;
      if (!(start.w > 0 && end.w > 0)) continue;
      auto fragment = [&](float t) {
        FragmentInput f;
        f.posEye = (mv * glsl::vec4(a.pos + (b.pos - a.pos) * t, 1)).xyz();
        f.normalEye = normalMat * (a.normal + (b.normal - a.normal) * t);
        f.color = a.color + (b.color - a.color) * t;
        f.fogDepth = a.fogDepth + (b.fogDepth - a.fogDepth) * t;
        return f;
      };
      const auto fa = fragment(enter), fb = fragment(leave);
      drawLineNDC(start, end, hasColors ? fa.color : baseColor,
                  hasColors ? fb.color : baseColor, lineWidth, fs, fa, fb, linetype, &along);
    }
  }

  // POINTS (GL_POINTS: one vertex each) — a depth-tested square splat.
  // §12.4.7 PointProperties: size = scale / (A + B·d + C·d²) clamped to
  // [min,max], d = eye distance. Defaults (scale 1, atten (1,0,0), min=max=1)
  // give the historic single pixel.
  // Lines and points: Blend tests depth without writing it and blends their
  // colour into the framebuffer, as transparent triangles do.
  void setPrimitiveBlend(BlendMode blend) { primitiveBlend_ = blend; }

  void drawPoints(const std::vector<Vertex> &verts,
                  const std::vector<std::uint32_t> &indices,
                  const glsl::mat4 &model, const glsl::mat4 &view,
                  const glsl::mat4 &proj, glsl::vec4 baseColor, bool hasColors,
                  float pointSizeScale = 1.0f, glsl::vec3 attenuation = {1, 0, 0},
                  float pointSizeMin = 1.0f, float pointSizeMax = 1.0f,
                  const FragmentShader &fs = {}, bool sprite = false) {
    const glsl::mat4 mv = view * model;
    const glsl::mat4 mvp = proj * mv;
    const glsl::mat3 normalMat = fs ? glsl::normalMatrix(runtime::Mat4{mv.m})
                                    : glsl::mat3::identity();
    for (std::uint32_t idx : indices) {
      const Vertex &v = verts[idx];
      const glsl::vec4 eye = mv * glsl::vec4(v.pos, 1.0f);
      const glsl::vec4 c = mvp * glsl::vec4(v.pos, 1.0f);
      if (!(c.w > 0) || std::abs(c.x) > c.w || std::abs(c.y) > c.w) continue;
      float sx, sy, sz;
      raster_detail::toScreen(c, region_, sx, sy, sz);
      if (sz <= 0.0f || sz > 1.0f) continue;
      const float d = glsl::length(eye.xyz());
      const float denominator = attenuation.x + attenuation.y * d + attenuation.z * d * d;
      const float size = denominator > 0.0f
          ? glsl::clampf(pointSizeScale / denominator, pointSizeMin, pointSizeMax)
          : pointSizeMax;
      if (!(size > 0.0f)) continue;
      const int px0 = (int)std::lround(sx), py0 = (int)std::lround(sy);
      glsl::vec4 shaded = hasColors ? v.color : baseColor;
      FragmentInput f;
      if (fs) {
        f.posEye = eye.xyz();
        f.normalEye = normalMat * v.normal;
        f.color = v.color;
        f.fogDepth = v.fogDepth;
        f.pointSprite = sprite;
        if (!sprite && !fs(f, shaded)) continue;
      }
      stamp(px0, py0, size, sz, shaded, fs, sprite && fs ? &f : nullptr);
    }
  }

private:
  bool inViewport(int x, int y) const {
    return x >= scissor_.x && x < scissor_.x + scissor_.width &&
           y >= scissor_.y && y < scissor_.y + scissor_.height;
  }

  void stamp(int x, int y, float size, float depth, const glsl::vec4 &color,
             const FragmentShader &shader = {}, FragmentInput *sprite = nullptr) {
    // A viewport-sized footprint may extend on either side of its center.
    // Bound the work before converting an authored size to an integer.
    const double limit = 2.0 * std::max(region_.width, region_.height) + 1;
    const auto side = std::llround(std::min(limit, std::max(1.0, static_cast<double>(size))));
    const auto left = x - side / 2, bottom = y - side / 2;
    const int x0 = std::max<long long>(left, scissor_.x);
    const int x1 = std::min<long long>(left + side, scissor_.x + scissor_.width);
    const int y0 = std::max<long long>(bottom, scissor_.y);
    const int y1 = std::min<long long>(bottom + side, scissor_.y + scissor_.height);
    const float uvStep = sprite ? 1.0f / static_cast<float>(side) : 0.0f;
    if (sprite) {
      sprite->dTexDx = {uvStep, 0};
      sprite->dTexDy = {0, uvStep};
    }
    for (int py = y0; py < y1; ++py)
      for (int px = x0; px < x1; ++px) {
        // A stamp pixel covers every sample; it is shaded when any sample is behind it.
        bool nearer = false;
        for (int k = 0; k < fb_.samples() && !nearer; ++k) nearer = depth > fb_.sampleDepth(px, py, k);
        if (!nearer) continue;
        auto shaded = color;
        if (sprite) {
          sprite->texcoord = {(static_cast<float>(px - left) + 0.5f) * uvStep,
                             (static_cast<float>(py - bottom) + 0.5f) * uvStep};
          if (!shader(*sprite, shaded)) continue;
        }
        // Blended, as for triangles: no depth write.
        fb_.fragment(px, py, depth, shaded, primitiveBlend_ == BlendMode::Blend);
      }
  }

  BlendMode primitiveBlend_ = BlendMode::Opaque;

  struct ClipVertex {
    glsl::vec4 clip{0, 0, 0, 1};
    glsl::vec3 posLocal{0, 0, 0}, normalLocal{0, 0, 1};
    glsl::vec3 posEye{0, 0, 0};
    glsl::vec3 normalEye{0, 0, 1};
    glsl::vec4 color{1, 1, 1, 1};
    std::vector<glsl::vec2> texcoordSets;
    std::vector<std::optional<glsl::vec3>> texcoordSets3;
    glsl::vec2 texcoord{0, 0};
    glsl::vec3 texcoord3{0, 0, 0};
    float fogDepth = -1.0f;
    float texcoordWeight = 1.0f;
    std::vector<float> texcoordSetWeights;

    float setWeight(std::size_t set) const {
      return set < texcoordSetWeights.size() ? texcoordSetWeights[set] : 1.0f;
    }
  };

  // `t` between coordinates with the weights a and b, whose own value there
  // goes to `weight`. Equal weights leave `t` as it is.
  static float weightedLerp(float a, float b, float t, float &weight) {
    weight = a + (b - a) * t;
    return a == b || weight == 0.0f ? t : t * b / weight;
  }

  static ClipVertex lerpCV(const ClipVertex &a, const ClipVertex &b, float t) {
    ClipVertex r;
    auto L4 = [t](glsl::vec4 x, glsl::vec4 y) { return x + (y - x) * t; };
    auto L3 = [t](glsl::vec3 x, glsl::vec3 y, std::optional<float> at = {}) { return x + (y - x) * at.value_or(t); };
    auto L2 = [](glsl::vec2 x, glsl::vec2 y, float at) { return x + (y - x) * at; };
    r.clip = L4(a.clip, b.clip);
    r.posLocal = L3(a.posLocal, b.posLocal);
    r.normalLocal = L3(a.normalLocal, b.normalLocal);
    r.posEye = L3(a.posEye, b.posEye);
    r.normalEye = L3(a.normalEye, b.normalEye);
    r.color = L4(a.color, b.color);
    r.fogDepth = a.fogDepth + (b.fogDepth - a.fogDepth) * t;
    const float primary = weightedLerp(a.texcoordWeight, b.texcoordWeight, t, r.texcoordWeight);
    r.texcoord = L2(a.texcoord, b.texcoord, primary);
    r.texcoord3 = L3(a.texcoord3, b.texcoord3, primary);
    std::vector<float> ts(std::max(a.texcoordSetWeights.size(), b.texcoordSetWeights.size()));
    r.texcoordSetWeights.resize(ts.size());
    for (std::size_t i = 0; i < ts.size(); ++i)
      ts[i] = weightedLerp(a.setWeight(i), b.setWeight(i), t, r.texcoordSetWeights[i]);
    const auto of = [&](std::size_t i) { return i < ts.size() ? ts[i] : t; };
    for (std::size_t i = 0;
         i < std::min(a.texcoordSets.size(), b.texcoordSets.size()); ++i)
      r.texcoordSets.push_back(L2(a.texcoordSets[i], b.texcoordSets[i], of(i)));
    for (std::size_t i = 0;
         i < std::min(a.texcoordSets3.size(), b.texcoordSets3.size()); ++i) {
      const auto &first = a.texcoordSets3[i], &second = b.texcoordSets3[i];
      auto &set = r.texcoordSets3.emplace_back();
      if (first && second) set = L3(*first, *second, of(i));
    }
    return r;
  }

  // Sutherland-Hodgman against one homogeneous half-space.
  template <typename Polygon, typename Distance>
  static std::vector<ClipVertex> clipPlane(const Polygon &in, Distance dist) {
    std::vector<ClipVertex> out;
    for (std::size_t i = 0; i < in.size(); ++i) {
      const ClipVertex &cur = in[i];
      const ClipVertex &nxt = in[(i + 1) % in.size()];
      const auto dc = dist(cur.clip), dn = dist(nxt.clip);
      bool inCur = dc >= 0.0f, inNxt = dn >= 0.0f;
      if (inCur) out.push_back(cur);
      if (inCur != inNxt) {
        const float t = static_cast<float>(dc / (dc - dn));
        out.push_back(lerpCV(cur, nxt, t));
      }
    }
    return out;
  }

  // A light or camera can sit inside a triangle. Clip straddlers
  // before perspective division so the fixed-point edge tests stay bounded.
  static std::vector<ClipVertex> clipFrustum(const std::array<ClipVertex, 3> &tri, float side) {
    std::vector<ClipVertex> poly(tri.begin(), tri.end());
    const auto clip = [&](auto dist) {
      if (std::any_of(poly.begin(), poly.end(), [&](const auto &v) { return dist(v.clip) < 0; }))
        poly = clipPlane(poly, dist);
    };
    clip([](const auto &c) { return double(c.z); });
    clip([](const auto &c) { return double(c.w) - c.z; });
    for (int axis : {0, 1})
      for (int sign : {1, -1})
        clip([=](const auto &c) { return double(c.w) * side + sign * c[axis]; });
    for (auto &v : poly) {
      auto &c = v.clip;
      if (!(c.w > 0 && std::isfinite(1 / c.w) && std::isfinite(c.w) &&
            std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z))) return {};
      c.x = std::clamp(c.x, -side * c.w, side * c.w);
      c.y = std::clamp(c.y, -side * c.w, side * c.w);
      c.z = std::clamp(c.z, 0.0f, c.w);
    }
    return poly;
  }

  template <int samples>
  void rasterTriangle(const normalmap::Frame *frame, const ClipVertex &a, const ClipVertex &b,
                      const ClipVertex &c, const raster_detail::ScreenTriangle &screen, BlendMode blend,
                      const FragmentShader &fs,
                      const runtime::extract::FillPropertiesDesc &fill,
                      const std::vector<glsl::vec4> &clipPlanesEye) {
    const auto &[x, y, z, invw, area2, frontFacing] = screen;

    // Coverage is tested as a GPU does: on positions snapped to 1/16 pixel (the subpixel
    // precision Vulkan guarantees), in exact integer arithmetic, with the top-left rule deciding a
    // sample that lies on an edge. Depth and varyings interpolate from the unsnapped positions.
    long long xs[3], ys[3];
    for (int k = 0; k < 3; ++k) {
      xs[k] = std::llround(static_cast<double>(x[k]) * 16.0);
      ys[k] = std::llround(static_cast<double>(y[k]) * 16.0);
    }
    const long long snappedArea = (xs[1] - xs[0]) * (ys[2] - ys[0]) - (xs[2] - xs[0]) * (ys[1] - ys[0]);
    if (snappedArea == 0) return;
    const long long orient = snappedArea > 0 ? 1 : -1;
    // Edge k runs from vertex k+1 to k+2. With the interior on its left (y up), it is a top edge
    // when it runs in -x horizontally and a left edge when it runs downward.
    long long dx[3], dy[3];
    bool topLeft[3];
    for (int k = 0; k < 3; ++k) {
      const int a = (k + 1) % 3, b = (k + 2) % 3;
      dx[k] = orient * (xs[b] - xs[a]);
      dy[k] = orient * (ys[b] - ys[a]);
      topLeft[k] = dy[k] < 0 || (dy[k] == 0 && dx[k] < 0);
    }
    const auto covers = [&](long long sx, long long sy) {
      for (int k = 0; k < 3; ++k) {
        const int a = (k + 1) % 3;
        const long long e = dx[k] * (sy - ys[a]) - dy[k] * (sx - xs[a]);
        if (e < 0 || (e == 0 && !topLeft[k])) return false;
      }
      return true;
    };

    const float invArea = 1.0f / area2;
    // Shadow depth bias slope scale 1. The depth plane uses unsnapped
    // coordinates, just like interpolation. Constant bias is at lookup.
    float slope = 0;
    if (blend == BlendMode::ShadowDepth) {
      const float dz1 = z[1] - z[0], dz2 = z[2] - z[0];
      const float dx = (dz1 * (y[2] - y[0]) - dz2 * (y[1] - y[0])) * invArea;
      const float dy = (dz2 * (x[1] - x[0]) - dz1 * (x[2] - x[0])) * invArea;
      slope = std::max(std::abs(dx), std::abs(dy));
    }
    const bool depthOnly = blend == BlendMode::ShadowDepth && !fs &&
                           clipPlanesEye.empty() && fill.filled;

    // Bounding box clamped to the viewport, snapped to even coords so 2x2 quads
    // align (helper invocations cover the same quad grid a GPU would use).
    const int right = scissor_.x + scissor_.width - 1, top = scissor_.y + scissor_.height - 1;
    const double leftX = std::max<double>(scissor_.x, std::floor(std::min({x[0], x[1], x[2]})));
    const double rightX = std::min<double>(right, std::ceil(std::max({x[0], x[1], x[2]})));
    const double bottomY = std::max<double>(scissor_.y, std::floor(std::min({y[0], y[1], y[2]})));
    const double topY = std::min<double>(top, std::ceil(std::max({y[0], y[1], y[2]})));
    if (!(leftX <= rightX && bottomY <= topY)) return;
    int minX = static_cast<int>(leftX), minY = static_cast<int>(bottomY);
    const int maxX = static_cast<int>(rightX), maxY = static_cast<int>(topY);
    minX &= ~1; minY &= ~1; // snap quad origin to even pixel.

    struct SampleOffset {
      float x, y;
      long long snappedX, snappedY;
    };
    std::array<SampleOffset, samples> offsets{};
    for (int k = 0; k < samples; ++k) {
      const float sx = samples == 1 ? 0.5f : Framebuffer::kOffsets4[k][0];
      const float sy = samples == 1 ? 0.5f : Framebuffer::kOffsets4[k][1];
      // The framebuffer's sample positions are exact multiples of 1/16.
      offsets[k] = {sx, sy, static_cast<long long>(sx * 16.0f),
                            static_cast<long long>(sy * 16.0f)};
    }

    // An edge is linear across the 32x32 subpixel positions of a quad. Walk its
    // maximum between quads; subtracting its span gives the minimum. Only quads
    // crossing an edge need the individual snapped sample tests.
    std::array<long long, 3> rowMax{}, span{}, stepX{}, stepY{};
    for (int k = 0; k < 3; ++k) {
      const int start = (k + 1) % 3;
      // The quad corners can extend beyond the tested samples. For very large
      // projected edges leave the quad partial and use the sample tests below.
      // With 32-bit pixel coordinates, these bounds keep both products in int64.
      constexpr long long limit = 1LL << 24;
      const auto bounded = [](long long v) { return v >= -limit && v <= limit; };
      if (!bounded(xs[start]) || !bounded(ys[start]) || !bounded(dx[k]) || !bounded(dy[k])) {
        span[k] = 1;
        continue;
      }
      const long long sx = minX * 16LL + (dy[k] < 0 ? 31 : 0);
      const long long sy = minY * 16LL + (dx[k] > 0 ? 31 : 0);
      rowMax[k] = dx[k] * (sy - ys[start]) - dy[k] * (sx - xs[start]) - !topLeft[k];
      span[k] = 31 * (std::abs(dx[k]) + std::abs(dy[k]));
      stepX[k] = -32 * dy[k];
      stepY[k] = 32 * dx[k];
    }

    const auto barycentric = [&, &x = screen.x, &y = screen.y](float sx, float sy) {
      return glsl::vec3{edge(x[1], y[1], x[2], y[2], sx, sy) * invArea,
                        edge(x[2], y[2], x[0], y[0], sx, sy) * invArea,
                        edge(x[0], y[0], x[1], y[1], sx, sy) * invArea};
    };

    // The varying layout and draw state are shared by every quad of this triangle.
    const auto sets = std::min({a.texcoordSets.size(), b.texcoordSets.size(), c.texcoordSets.size()});
    const auto sets3 = std::min({a.texcoordSets3.size(), b.texcoordSets3.size(), c.texcoordSets3.size()});
    std::array<FragmentInput, 4> q; // (0,0)(1,0)(0,1)(1,1)
    for (auto &f : q) {
      f.uvFrame=frame;
      f.texcoordSets.resize(sets);
      f.dTexSetsDx.resize(sets);
      f.dTexSetsDy.resize(sets);
      f.texcoordSets3.resize(sets3);
      f.frontFacing = frontFacing;
      f.eyeToWorld = &eyeToWorld_;
      f.texcoord3Authored = texcoords3Authored_;
      f.texcoord3BoxDefault = texcoords3BoxDefault_;
    }

    for (int qy = minY; qy <= maxY; qy += 2) {
      auto quadMax = rowMax;
      for (int k = 0; k < 3; ++k) rowMax[k] += stepY[k];
      for (int qx = minX; qx <= maxX; qx += 2) {
        const auto maxEdge = quadMax;
        for (int k = 0; k < 3; ++k) quadMax[k] += stepX[k];
        if (maxEdge[0] < 0 || maxEdge[1] < 0 || maxEdge[2] < 0) continue;
        const bool inside = maxEdge[0] >= span[0] && maxEdge[1] >= span[1] &&
                            maxEdge[2] >= span[2];
        std::array<unsigned, 4> covered{};
        std::array<std::array<float, samples>, 4> sampleDepth{};
        std::array<glsl::vec3, 4> centre;
        bool anyCovered = false;
        for (int sub = 0; sub < 4; ++sub) {
          const int px = qx + (sub & 1);
          const int py = qy + (sub >> 1);
          if (!inViewport(px, py)) continue;
          auto *storedDepth = fb_.depthSamples(px, py);
          for (int k = 0; k < samples; ++k) {
            const auto &offset = offsets[k];
            if (!inside && !covers(px * 16LL + offset.snappedX, py * 16LL + offset.snappedY))
              continue;
            const auto bc = barycentric(px + offset.x, py + offset.y);
            // Interpolate z/w affinely at the unsnapped sample. Differences
            // preserve a constant plane exactly, including ties with stamps.
            float depth;
            if (blend == BlendMode::ShadowDepth) {
              depth = bc.x * z[0] + bc.y * z[1] + bc.z * z[2];
              depth = std::clamp(depth + slope, 0.0f, 1.0f);
              if (!(depth < storedDepth[k])) continue;
              if (depthOnly) {
                storedDepth[k] = depth;
                continue;
              }
            } else {
              depth = z[0] + bc.y * (z[1] - z[0]) + bc.z * (z[2] - z[0]);
              if (!(depth > storedDepth[k] && depth <= 1.0f)) continue;
            }
            // Test before shading, but defer writes until after discard.
            if constexpr (samples == 1) centre[sub] = bc;
            sampleDepth[sub][k] = depth;
            covered[sub] |= 1u << k;
            anyCovered = true;
          }
        }
        if (!anyCovered) continue;

        // Only lanes 0, 1 and 2 feed the coarse derivatives. A single
        // sample is already at the centre, so reuse its unsnapped weights.
        for (int sub = 0; sub < 4; ++sub) {
          if (!covered[sub] && (!textureInputs_ || sub == 3)) continue;
          const auto bc = samples == 1 && covered[sub]
                              ? centre[sub]
                              : barycentric(qx + (sub & 1) + 0.5f, qy + (sub >> 1) + 0.5f);
          const float w0 = bc.x * invw[0], w1 = bc.y * invw[1], w2 = bc.z * invw[2];
          const float iw = w0 + w1 + w2;
          const float rw = (std::fabs(iw) > 1e-12f) ? 1.0f / iw : 0.0f;
          const auto interpolate = [=](auto v0, auto v1, auto v2) {
            return (v0 * w0 + v1 * w1 + v2 * w2) * rw;
          };
          FragmentInput &f = q[sub];
          f.posEye = interpolate(a.posEye, b.posEye, c.posEye);
          f.normalEye = interpolate(a.normalEye, b.normalEye, c.normalEye);
          if (covered[sub]) {
            f.color = interpolate(a.color, b.color, c.color);
            f.fogDepth = interpolate(a.fogDepth, b.fogDepth, c.fogDepth);
          }
          if (!textureInputs_) continue;
          f.posLocal = interpolate(a.posLocal, b.posLocal, c.posLocal);
          f.normalLocal = interpolate(a.normalLocal, b.normalLocal, c.normalLocal);
          // §33.4.5: divide the coordinates by the weight interpolated with them.
          const auto weighted = [&](auto v0, auto v1, auto v2, float q0, float q1, float q2) {
            const float sum = w0 * q0 + w1 * q1 + w2 * q2;
            if ((q0 == q1 && q0 == q2) || sum == 0.0f) return interpolate(v0, v1, v2);
            return (v0 * (w0 * q0) + v1 * (w1 * q1) + v2 * (w2 * q2)) * (1.0f / sum);
          };
          const auto inSet = [&](std::size_t i, auto v0, auto v1, auto v2) {
            return weighted(v0, v1, v2, a.setWeight(i), b.setWeight(i), c.setWeight(i));
          };
          f.texcoord = weighted(a.texcoord, b.texcoord, c.texcoord, a.texcoordWeight,
                                b.texcoordWeight, c.texcoordWeight);
          f.texcoord3 = weighted(a.texcoord3, b.texcoord3, c.texcoord3, a.texcoordWeight,
                                 b.texcoordWeight, c.texcoordWeight);
          for (std::size_t i = 0; i < sets; ++i)
            f.texcoordSets[i] = inSet(i, a.texcoordSets[i], b.texcoordSets[i], c.texcoordSets[i]);
          for (std::size_t i = 0; i < sets3; ++i) {
            const auto &first = a.texcoordSets3[i], &second = b.texcoordSets3[i],
                       &third = c.texcoordSets3[i];
            if (first && second && third) f.texcoordSets3[i] = inSet(i, *first, *second, *third);
          }
        }

        // Coarse screen-space derivatives (one pair per quad, as GL coarse mode):
        // ddx = right - left (subpix 1 - 0); ddy = top - bottom (subpix 2 - 0).
        for (int sub = 0; sub < 4; ++sub) {
          if (!covered[sub]) continue;
          FragmentInput &f = q[sub];
          if (textureInputs_) {
            f.dPosEyeDx = q[1].posEye - q[0].posEye;
            f.dPosEyeDy = q[2].posEye - q[0].posEye;
            f.dTexDx = q[1].texcoord - q[0].texcoord;
            f.dTexDy = q[2].texcoord - q[0].texcoord;
            f.dPosLocalDx = q[1].posLocal - q[0].posLocal;
            f.dPosLocalDy = q[2].posLocal - q[0].posLocal;
            f.dNormalLocalDx = q[1].normalLocal - q[0].normalLocal;
            f.dNormalLocalDy = q[2].normalLocal - q[0].normalLocal;
            f.dNormalEyeDx = q[1].normalEye - q[0].normalEye;
            f.dNormalEyeDy = q[2].normalEye - q[0].normalEye;
            for (std::size_t i = 0; i < sets; ++i) {
              f.dTexSetsDx[i] = q[1].texcoordSets[i] - q[0].texcoordSets[i];
              f.dTexSetsDy[i] = q[2].texcoordSets[i] - q[0].texcoordSets[i];
            }
          }
          // (§11.4.1): a clip plane is satisfied where
          // a*x+b*y+c*z+d >= 0; discard the fragment in the clipped half-space.
          // Planes are eye-space (the space the interpolated vPosEye lives in).
          bool clipped = false;
          for (const glsl::vec4 &pl : clipPlanesEye)
            if (pl.x * f.posEye.x + pl.y * f.posEye.y +
                pl.z * f.posEye.z + pl.w < 0.0f) { clipped = true; break; }
          if (clipped) continue;
          const int px = qx + (sub & 1);
          const int py = qy + (sub >> 1);
          const bool hatch = fill.hatched && hatchAt(px, py, fill.hatchStyle);
          if (!fill.filled && !hatch) continue; // hole: no color or depth write.
          f.hatch = hatch;
          glsl::vec4 out;
          if (fs && !fs(f, out)) continue; // discard.
          if (blend == BlendMode::Opaque) {
            fb_.writeOpaque(px, py, covered[sub], sampleDepth[sub], out);
            continue;
          }
          for (int k = 0; k < samples; ++k) {
            if (!(covered[sub] >> k & 1u)) continue;
            if (blend == BlendMode::ShadowDepth) {
              fb_.setSampleDepth(px, py, k, sampleDepth[sub][k]);
            } else {
              // Transparency: test against opaque depth, do not write depth.
              fb_.blendSample(px, py, k, out);
            }
          }
        }
      }
    }
  }

  static float edge(float ax, float ay, float bx, float by, float px, float py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
  }

  static bool hatchAt(int x, int y, int style) {
    const auto line = [](int n) { return n % 8 == 0; };
    switch (style) {
    case 2: return line(x);
    case 3: return line(x - y);
    case 4: return line(x + y);
    case 5: return line(x) || line(y);
    case 6: return line(x - y) || line(x + y);
    default: return line(y); // 1, and every unsupported registered style.
    }
  }

  // Depth-tested constant-color line in NDC->screen (Bresenham-ish DDA). `width`
  // is the square stamp width in pixels (1 = a thin line).
  void drawLineNDC(const glsl::vec4 &ca, const glsl::vec4 &cb, glsl::vec4 cola,
                   glsl::vec4 colb, float width = 1,
                   const FragmentShader &fs = {},
                   const FragmentInput &fa = {}, const FragmentInput &fb = {},
                   int linetype = 1, float *along = nullptr) {
    float ax, ay, az, bx, by, bz;
    raster_detail::toScreen(ca, region_, ax, ay, az);
    raster_detail::toScreen(cb, region_, bx, by, bz);
    const int steps =
        std::max(1, (int)std::ceil(std::max(std::fabs(bx - ax), std::fabs(by - ay))));
    const float length = std::hypot(bx - ax, by - ay);
    const float start = along ? *along : 0.0f;
    if (along) *along = start + length;
    for (int s = 0; s <= steps; ++s) {
      const float t = (float)s / steps;
      if (!linetypeOn(linetype, start + t * length, width)) continue;
      const int cx = (int)std::lround(ax + (bx - ax) * t);
      const int cy = (int)std::lround(ay + (by - ay) * t);
      const float pz = az + (bz - az) * t;
      if (pz <= 0.0f || pz > 1.0f) continue;
      glsl::vec4 col = cola + (colb - cola) * t;
      if (fs) {
        FragmentInput f;
        f.posEye = fa.posEye + (fb.posEye - fa.posEye) * t;
        f.normalEye = fa.normalEye + (fb.normalEye - fa.normalEye) * t;
        f.color = fa.color + (fb.color - fa.color) * t;
        f.fogDepth = fa.fogDepth + (fb.fogDepth - fa.fogDepth) * t;
        if (!fs(f, col)) continue;
      }
      stamp(cx, cy, width, pz, col);
    }
  }

  Framebuffer &fb_;
  runtime::extract::ViewportRegion region_;
  runtime::extract::ViewportRegion scissor_; // region_ narrowed by any clip
  glsl::mat3 eyeToWorld_ = glsl::mat3::identity(); // of the current drawTriangles.
  bool texcoords3Authored_ = false;
  bool texcoords3BoxDefault_ = true;
  bool textureInputs_ = true;
};

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_RASTERIZER_HPP
