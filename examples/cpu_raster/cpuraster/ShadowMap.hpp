// ADR-0113: one single-sample depth layer per light view. Clip depth is
// [0,w], as in WebGPU. The colour pass supplies eye-space receiver positions.
#ifndef X3D_CPURASTER_SHADOW_MAP_HPP
#define X3D_CPURASTER_SHADOW_MAP_HPP

#include "CameraFit.hpp"
#include "RenderItem.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace x3d::cpuraster::shadow {

inline constexpr int side = 1024;
inline constexpr int maxFaces = 48; // Eight point lights, 192 MiB of depth per view.

struct Frustum {
  runtime::Mat4 view;
  runtime::Mat4 projection;
};

// Conservatively intersect the light scope with each camera half-space.
// The maximum plane distance bounds how far any coordinate can move from
// the supporting corner. Constant planes (infinite far) need no division.
inline runtime::Aabb receivers(const runtime::Aabb &box, const runtime::Mat4 &clip) {
  float lo[]{box.min.x, box.min.y, box.min.z}, hi[]{box.max.x, box.max.y, box.max.z};
  for (int axis : {2, 0, 1}) {
    for (int sign : {1, -1}) {
      auto plane = [&](int c) {
        return (axis == 2 && sign == 1 ? 0.0 : double(clip.m[4*c+3])) +
               sign * double(clip.m[4*c+axis]);
      };
      double d = plane(3);
      for (int i = 0; i < 3; ++i) d += plane(i) * (plane(i) > 0 ? hi[i] : lo[i]);
      if (d < 0) return {};
      for (int i = 0; i < 3; ++i) {
        if (plane(i) > 0) lo[i] = std::max(lo[i], float(hi[i] - d / plane(i)));
        if (plane(i) < 0) hi[i] = std::min(hi[i], float(lo[i] - d / plane(i)));
      }
    }
  }
  return {{lo[0],lo[1],lo[2]}, {hi[0],hi[1],hi[2]}, false};
}

inline std::vector<Frustum> frusta(const runtime::extract::LightDesc &light,
                                   const runtime::Aabb &bounds, const runtime::Mat4 *clip = nullptr) {
  using Type = runtime::extract::LightDesc::Type;
  using runtime::Mat4;
  using core::SFVec3f;
  const auto orient = [](SFVec3f axis) {
    const auto dir = runtime::vec3::normalize(axis);
    const SFVec3f up = std::abs(dir.y) > 0.99f ? SFVec3f{1, 0, 0} : SFVec3f{0, 1, 0};
    return runtime::extract::lookAt({}, axis, up);
  };
  if (light.type == Type::Directional) {
    // Fit a sphere around both casters and receivers. A non-casting floor
    // still has to be inside the depth range.
    const auto visible = clip ? receivers(bounds, *clip) : bounds;
    const auto size = visible.size();
    const float r = std::hypot(size.x, size.y, size.z) * (0.5f * 65 / 64);
    if (!(r > 0 && std::isfinite(1 / r) && std::isfinite(r))) return {};
    if (!(runtime::vec3::length(light.worldDirection) > 0)) return {};
    const auto center = visible.center();
    const auto view = orient(light.worldDirection) *
                      Mat4::translation({-center.x, -center.y, -center.z});
    auto proj = Mat4::identity();
    proj.m[0] = proj.m[5] = 1 / r;
    // Off-screen casters still need the entire light-space depth span.
    const auto span = bounds.size();
    const float depth = clip ? std::hypot(span.x, span.y, span.z) * (65.0f / 64) : r;
    proj.m[10] = -0.5f / depth;
    proj.m[14] = 0.5f;
    return {{view, proj}};
  }

  // Project in the same scaled light frame as the radius and spot cone.
  const float near = light.radius / 4096;
  if (!(near > 0 && std::isfinite(near))) return {};
  const auto p = light.worldLocation;
  const auto frame = light.worldToFalloff * Mat4::translation({-p.x, -p.y, -p.z});
  Mat4 proj{};
  proj.m[0] = proj.m[5] = 1;
  proj.m[10] = -4096.0f / 4095;
  proj.m[11] = -1;
  proj.m[14] = near * proj.m[10];
  if (light.type == Type::Spot && light.cutOffAngle < 1.4f) {
    const auto axis = frame.transformDirection(light.worldDirection);
    if (!(light.cutOffAngle > 0 && runtime::vec3::length(axis) > 0)) return {};
    proj.m[0] = proj.m[5] = 1 / std::tan(light.cutOffAngle);
    if (!std::isfinite(proj.m[0])) return {};
    return {{orient(axis) * frame, proj}};
  }

  // Point lights and wide spots. Exact 90 degree faces, in lookup tie
  // order. The +/-Y faces have +Z/-Z up, as for generated cube maps.
  std::vector<Frustum> cube;
  for (SFVec3f axis : {SFVec3f{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0},
                       {0, 1, 0}, {0, -1, 0}}) {
    const SFVec3f up{0, axis.y == 0 ? 1.0f : 0.0f, axis.y};
    cube.push_back({runtime::extract::lookAt({}, axis, up) * frame, proj});
  }
  return cube;
}

struct Face {
  glsl::mat4 eyeToClip;
  std::vector<float> depth;
};

struct Map {
  std::vector<Face> faces;

  // The occluded fraction of the 3 x 3 texel block around the receiver's
  // texel, after moving the receiver one texel along its unit normal.
  float occlusion(glsl::vec3 posEye, glsl::vec3 normalEye = {}) const {
    // The first in-range cube face has the largest axial distance.
    for (const Face &face : faces) {
      auto c = face.eyeToClip * glsl::vec4(posEye, 1);
      if (!(c.w > 0 && std::isfinite(c.w) && std::abs(c.x) <= c.w &&
            std::abs(c.y) <= c.w && c.z >= 0 && c.z <= c.w)) continue;
      // One texel at the receiver's depth, in eye units.
      const auto &m = face.eyeToClip.m;
      const float texel = 2 * c.w / (side * glsl::length(glsl::vec3{m[0], m[4], m[8]}));
      const float n = glsl::length(normalEye);
      if (n > 0.5f && n < 2.0f) {
        c = face.eyeToClip * glsl::vec4(posEye + normalEye * texel, 1);
        if (!(c.w > 0 && std::isfinite(c.w))) return 0;
      }
      // Nearest, clamp to edge. Quantise in top-down texture coordinates
      // before converting to the rasterizer's bottom-up storage.
      const auto index = [](float v) {
        return std::clamp(static_cast<int>(std::floor((0.5f + 0.5f * v) * side)), 0, side - 1);
      };
      const int x = index(c.x / c.w), y = side - 1 - index(-c.y / c.w);
      const float z = c.z / c.w - 0x1p-20f;
      int count = 0;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int tx = std::clamp(x + dx, 0, side - 1), ty = std::clamp(y + dy, 0, side - 1);
          count += z > face.depth[ty * side + tx];
        }
      return static_cast<float>(count) * (1.0f / 9);
    }
    return 0;
  }
};

} // namespace x3d::cpuraster::shadow

#endif // X3D_CPURASTER_SHADOW_MAP_HPP
