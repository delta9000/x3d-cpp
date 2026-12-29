// CameraFit.hpp — projection and framing helpers over CameraDesc, shared by
// every host so none keeps a private copy: the X3D min-dimension field of view
// as a vertical angle, GL-convention projection matrices, a look-at view, clip
// planes that cover a bounding box, and a view-all camera for a scene with no
// bound Viewpoint. namespace x3d::runtime::extract.
#ifndef X3D_RUNTIME_EXTRACT_CAMERAFIT_HPP
#define X3D_RUNTIME_EXTRACT_CAMERAFIT_HPP

#include "Aabb.hpp"
#include "Mat4.hpp"
#include "RenderItemView.hpp"
#include "Vec3.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace x3d::runtime::extract {

/// `fov` if it is a usable field of view, else the X3D default 0.7854 (π/4).
/// §23.4.5 bounds fieldOfView to (0, π); content is untrusted, and an angle
/// outside that range gives an infinite, NaN or inverted projection.
inline float usableFov(float fov) {
  constexpr float kPi = 3.14159265358979f;
  return fov > 0.0f && fov < kPi ? fov : 0.7854f;
}

/// The vertical angle of `camera.fieldOfView` for a viewport of width/height
/// `aspect`. X3D's fieldOfView spans the shorter side (§23.4.5): it is the
/// vertical angle when the viewport is wider than tall, and is widened for a
/// tall viewport.
inline float verticalFov(const CameraDesc &camera, float aspect) {
  const float fov = usableFov(camera.fieldOfView);
  if (!(aspect > 0.0f) || aspect >= 1.0f) return fov;
  return 2.0f * std::atan(std::tan(0.5f * fov) / aspect);
}

/// Perspective projection (GL clip space, z in [-1, 1]) whose `minFov` spans
/// the shorter viewport side.
inline Mat4 perspective(float minFov, float aspect, float near, float far) {
  const double cot = 1.0 / std::tan(0.5 * usableFov(minFov));
  const double span = static_cast<double>(far) - near;
  Mat4 proj{};
  proj.m[0] = static_cast<float>(cot / std::max(1.0f, aspect));
  proj.m[5] = static_cast<float>(cot * std::min(1.0f, aspect));
  proj.m[10] = static_cast<float>(-(static_cast<double>(far) + near) / span);
  proj.m[11] = -1.0f;
  proj.m[14] = static_cast<float>(-2.0 * far * near / span);
  return proj;
}

/// The projection of `camera` for a viewport of width/height `aspect`:
/// perspective from fieldOfView, or orthographic from orthoExtents().
inline Mat4 projection(const CameraDesc &camera, float aspect) {
  const double near = camera.nearPlane, far = camera.farPlane;
  if (!camera.ortho)
    return perspective(camera.fieldOfView, aspect, camera.nearPlane, camera.farPlane);
  const auto e = orthoExtents(camera, aspect);
  auto proj = Mat4::identity();
  proj.m[0] = static_cast<float>(1.0 / e.halfWidth);
  proj.m[5] = static_cast<float>(1.0 / e.halfHeight);
  proj.m[10] = static_cast<float>(-2.0 / (far - near));
  proj.m[12] = static_cast<float>(-e.centerX / e.halfWidth);
  proj.m[13] = static_cast<float>(-e.centerY / e.halfHeight);
  proj.m[14] = static_cast<float>(-(far + near) / (far - near));
  return proj;
}

// ADR-0119. Keep the SDK's X3D framing in x and y. Replace the depth
// row directly, without subtracting a rounded forward depth from one.
inline Mat4 reverseProjection(const CameraDesc &camera, float aspect) {
  auto p = projection(camera, aspect);
  const double n = camera.nearPlane, f = camera.farPlane;
  if (camera.ortho) {
    p.m[10] = static_cast<float>(1 / (f - n));
    p.m[14] = static_cast<float>(f / (f - n));
  } else {
    p.m[10] = camera.farLimited ? static_cast<float>(n / (f - n)) : 0;
    p.m[14] = camera.farLimited ? static_cast<float>(n * f / (f - n)) : camera.nearPlane;
  }
  return p;
}

/// Generalized perspective for a rectangular screen, in wall-aligned eye
/// coordinates. Compose with offAxisView for a world-to-clip transform.
inline Mat4 offAxisView(SFVec3f eye, SFVec3f ll, SFVec3f lr, SFVec3f ul) {
  const auto right = vec3::normalize(vec3::sub(lr, ll));
  const auto up = vec3::normalize(vec3::sub(ul, ll));
  const auto normal = vec3::normalize(vec3::cross(right, up));
  Mat4 view = Mat4::identity();
  int row = 0;
  for (auto axis : {right, up, normal}) {
    view.m[row] = axis.x;
    view.m[row + 4] = axis.y;
    view.m[row + 8] = axis.z;
    view.m[row + 12] = -vec3::dot(axis, eye);
    ++row;
  }
  return view;
}

inline Mat4 offAxisProjection(SFVec3f eye, SFVec3f ll, SFVec3f lr, SFVec3f ul,
                              double n, double f, bool limited, bool reverse = false) {
  const auto view = offAxisView(eye, ll, lr, ul);
  const auto a = view.transformPoint(ll);
  const double w = view.transformDirection(vec3::sub(lr, ll)).x;
  const double h = view.transformDirection(vec3::sub(ul, ll)).y;
  if (!(w > 0 && h > 0 && a.z < 0 && n > 0 && (!limited || f > n))) return {};
  Mat4 p{};
  p.m[0] = static_cast<float>(-2 * a.z / w);
  p.m[5] = static_cast<float>(-2 * a.z / h);
  p.m[8] = static_cast<float>(1 + 2 * a.x / w);
  p.m[9] = static_cast<float>(1 + 2 * a.y / h);
  p.m[11] = -1;
  const double scale = limited ? f / (f - n) : 1;
  p.m[10] = static_cast<float>(reverse ? (limited ? n / (f - n) : 0) : -scale);
  p.m[14] = static_cast<float>((reverse ? n : -n) * scale);
  return p;
}

inline Mat4 reverseOffAxisProjection(SFVec3f eye, SFVec3f ll, SFVec3f lr, SFVec3f ul,
                                     float n, float f, bool limited) {
  return offAxisProjection(eye, ll, lr, ul, n, f, limited, true);
}

/// World->camera matrix of an eye at `eye` looking at `center`, `up` roughly up.
inline Mat4 lookAt(const SFVec3f &eye, const SFVec3f &center, const SFVec3f &up) {
  const SFVec3f f = vec3::normalize(vec3::sub(center, eye));
  const SFVec3f s = vec3::normalize(vec3::cross(f, up));
  const SFVec3f u = vec3::cross(s, f);
  Mat4 m = Mat4::identity();
  m.m[0] = s.x; m.m[4] = s.y; m.m[8] = s.z;    m.m[12] = -vec3::dot(s, eye);
  m.m[1] = u.x; m.m[5] = u.y; m.m[9] = u.z;    m.m[13] = -vec3::dot(u, eye);
  m.m[2] = -f.x; m.m[6] = -f.y; m.m[10] = -f.z; m.m[14] = vec3::dot(f, eye);
  return m;
}

/// Pixels of a surface, lower-left origin.
struct ScreenBox {
  float left, right, bottom, top;
};

/// The part of `region` where `camera` may show something of `bounds` (world),
/// or nothing when the box is behind the near plane or beside the view.
inline std::optional<ScreenBox> screenBox(const Aabb &bounds, const CameraDesc &camera,
                                          const ViewportRegion &region) {
  if (bounds.empty || region.empty()) return std::nullopt;
  const Mat4 toClip = projection(camera, region.aspect);
  const auto &host = camera.projection;
  const auto fromHost = host ? host->inverseClip.tryInverse() : std::nullopt;
  if (host && !fromHost) return std::nullopt;
  constexpr float kFar = std::numeric_limits<float>::infinity();
  float left = kFar, right = -kFar, bottom = kFar, top = -kFar;
  int behind = 0;
  for (int i = 0; i < 8; ++i) {
    const SFVec3f corner{(i & 1) ? bounds.max.x : bounds.min.x, (i & 2) ? bounds.max.y : bounds.min.y,
                         (i & 4) ? bounds.max.z : bounds.min.z};
    if (host) {
      // A host's volume may span the whole surface and not only this region.
      const auto &m = fromHost->m;
      const float w = m[3] * corner.x + m[7] * corner.y + m[11] * corner.z + m[15];
      if (!(w > 1e-6f)) {
        ++behind;
        continue;
      }
      float x = (m[0] * corner.x + m[4] * corner.y + m[8] * corner.z + m[12]) / w;
      float y = (m[1] * corner.x + m[5] * corner.y + m[9] * corner.z + m[13]) / w;
      if (host->width) x = ((x + 1) * 0.5f * static_cast<float>(host->width) - static_cast<float>(region.x)) / static_cast<float>(region.width) * 2 - 1;
      if (host->height) y = ((y + 1) * 0.5f * static_cast<float>(host->height) - static_cast<float>(region.y)) / static_cast<float>(region.height) * 2 - 1;
      left = std::min(left, x), right = std::max(right, x);
      bottom = std::min(bottom, y), top = std::max(top, y);
      continue;
    }
    const auto p = camera.viewMatrix.transformPoint(corner);
    if (-p.z < camera.nearPlane) {
      ++behind;
      continue;
    }
    const float w = camera.ortho ? 1.0f : -p.z;
    const float x = (toClip.m[0] * p.x + toClip.m[8] * p.z + toClip.m[12]) / w;
    const float y = (toClip.m[5] * p.y + toClip.m[9] * p.z + toClip.m[13]) / w;
    left = std::min(left, x), right = std::max(right, x);
    bottom = std::min(bottom, y), top = std::max(top, y);
  }
  if (behind == 8) return std::nullopt;
  if (behind) left = bottom = -1, right = top = 1; // a box around the eye can reach every edge
  left = std::max(left, -1.0f), right = std::min(right, 1.0f);
  bottom = std::max(bottom, -1.0f), top = std::min(top, 1.0f);
  if (!(left <= right && bottom <= top)) return std::nullopt;
  const auto pixel = [](int origin, int size, float v) {
    return static_cast<float>(origin) + (v + 1) * 0.5f * static_cast<float>(size);
  };
  return ScreenBox{pixel(region.x, region.width, left), pixel(region.x, region.width, right),
                   pixel(region.y, region.height, bottom), pixel(region.y, region.height, top)};
}

/// Set near and far so `bounds` (world) fits between them for `camera`'s view:
/// far reaches past the box (at least 100 diagonals), near is a thousandth of
/// the diagonal. An empty or zero-size box leaves the planes alone.
inline void fitClipPlanes(CameraDesc &camera, const Aabb &bounds) {
  if (bounds.empty) return;
  const auto size = bounds.size();
  const float diag = std::hypot(size.x, size.y, size.z);
  if (!(diag > 0)) return;
  const auto center = camera.viewMatrix.transformPoint(bounds.center());
  camera.farPlane = std::max(diag * 100.0f, std::hypot(center.x, center.y, center.z) + diag);
  camera.nearPlane = std::max(std::numeric_limits<float>::min(), diag * 0.001f);
}

/// A perspective camera that frames `bounds` (world): it looks at the box
/// centre from `direction` (from the centre toward the eye), far enough that
/// the bounding sphere fits the min-dimension `fov`, times `margin`. Near and
/// far come from fitClipPlanes. An empty box frames the unit sphere at the
/// origin. Hosts use it when no Viewpoint is bound.
inline CameraDesc fitCamera(const Aabb &bounds, float fov, SFVec3f direction = {0, 0, 1},
                            float margin = 1.0f) {
  CameraDesc camera;
  fov = usableFov(fov);
  camera.fieldOfView = fov;
  const SFVec3f center = bounds.empty ? SFVec3f{0, 0, 0} : bounds.center();
  const auto size = bounds.empty ? SFVec3f{0, 0, 0} : bounds.size();
  const float diag = std::hypot(size.x, size.y, size.z);
  const float radius = diag > 0 ? 0.5f * diag : 1.0f;
  const float distance = radius / std::sin(std::max(0.1f, fov) * 0.5f) * margin;
  SFVec3f dir = vec3::normalize(direction);
  if (vec3::length(dir) < 0.5f) dir = {0, 0, 1};
  const SFVec3f up = std::abs(dir.y) > 0.999f ? SFVec3f{0, 0, -1} : SFVec3f{0, 1, 0};
  camera.viewMatrix = lookAt(vec3::add(center, vec3::scale(dir, distance)), center, up);
  if (bounds.empty) {
    camera.nearPlane = 0.001f * radius;
    camera.farPlane = distance + 100.0f * radius;
  } else {
    fitClipPlanes(camera, bounds);
  }
  return camera;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_CAMERAFIT_HPP
