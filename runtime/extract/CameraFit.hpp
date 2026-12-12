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
