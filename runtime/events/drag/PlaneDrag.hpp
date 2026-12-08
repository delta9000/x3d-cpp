// PlaneDrag.hpp — pure PlaneSensor drag math (ISO/IEC 19775-1:2023 §20.4.2 +
// drag-sensor common §20.2.2). No node/System coupling: a single free function
// over plain SF* values, unit-testable in isolation.
// Frames: the sensor's own frame is its parent group's (`localFrame`, built by
// the caller); the tracking frame is that frame turned by axisRotation (A).
// Inputs and outputs are in the sensor's own frame; the plane and the clamp
// work in the tracking frame:
//   s0 = A^-1 * p0                  (p0 = activation hit, frozen at activation)
//   Tracking plane: z = s0.z of the tracking frame, through the press point.
//   Per motion: intersect the world ray, carried into the tracking frame,
//     with that plane at Q_s.
//     trackPoint_changed = A * Q_s   (unclamped)
//     u = (Q_s - s0) + A^-1 * offset (offset's tracking z passes through)
//     u.x, u.y clamped by clampDim; translation_changed = A * u
//   clampDim: min>max -> unclamped; min==max -> locked to min; else std::clamp.
// So a rotated sensor's outputs and its offset share the frame of a Transform
// beside it; with no axisRotation the frames agree.
#ifndef X3D_RUNTIME_DRAG_PLANE_DRAG_HPP
#define X3D_RUNTIME_DRAG_PLANE_DRAG_HPP

#include "Mat4.hpp" // Mat4, SFVec3f, SFVec2f
#include "Ray.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime {

struct PlaneDragResult {
  SFVec3f trackPoint{0, 0, 0};  // unclamped plane intersection, sensor's own frame
  SFVec3f translation{0, 0, 0}; // clamped translation_changed, sensor's own frame
  bool valid = true;            // false if the bearing misses the plane
};

// Per-component clamp: min>max => unclamped; min==max => locked to min; else clamp.
inline float planeClampDim(float v, float mn, float mx) {
  if (mn > mx) return v;       // unclamped
  if (mn == mx) return mn;     // locked (line sensor)
  return std::clamp(v, mn, mx);
}

// planeDrag — one pointer-motion evaluation.
//   localFrame: world matrix of the sensor's parent group.
//   axisRotation: the sensor's axisRotation (frozen at activation by the caller).
//   p0: activation hit in the sensor's own frame (defines the plane).
//   worldRay: current bearing in world space.
//   offset: SFVec3f accumulator in the sensor's own frame.
//   minPosition/maxPosition: per-component (X,Y) clamp bounds, tracking frame.
inline PlaneDragResult planeDrag(const Mat4 &localFrame,
                                 const SFRotation &axisRotation,
                                 const SFVec3f &p0, const Ray &worldRay,
                                 const SFVec3f &offset,
                                 const SFVec2f &minPosition,
                                 const SFVec2f &maxPosition) {
  PlaneDragResult out;
  // A singular sensor frame (zero scale) has no tracking plane to drag on.
  const auto invOpt = localFrame.tryInverse();
  if (!invOpt) {
    out.valid = false;
    out.trackPoint = p0;
    out.translation = offset;
    return out;
  }
  const Mat4 &inv = *invOpt;
  const Mat4 A = Mat4::rotation(axisRotation);
  const Mat4 Ainv = A.inverse(); // a rotation: always invertible

  const SFVec3f Os = Ainv.transformDirection(inv.transformPoint(worldRay.origin));
  const SFVec3f Ds = Ainv.transformDirection(inv.transformDirection(worldRay.direction));
  const SFVec3f s0 = Ainv.transformDirection(p0);

  if (std::fabs(Ds.z) < 1e-9f) {
    // Ray (near-)parallel to the tracking plane: no finite intersection.
    // Spec allows implementation-defined handling; we flag invalid so the
    // caller (System) can hold the last valid value.
    out.valid = false;
    out.trackPoint = p0;
    out.translation = offset;
    return out;
  }

  const float t = (s0.z - Os.z) / Ds.z;
  if (!(t >= 0.0f)) {
    // The plane lies behind the pointer: the bearing does not reach it.
    out.valid = false;
    out.trackPoint = p0;
    out.translation = offset;
    return out;
  }
  const SFVec3f Qs{Os.x + t * Ds.x, Os.y + t * Ds.y, Os.z + t * Ds.z};
  out.trackPoint = A.transformDirection(Qs); // unclamped

  const SFVec3f offS = Ainv.transformDirection(offset);
  const SFVec3f u{planeClampDim(Qs.x - s0.x + offS.x, minPosition.x, maxPosition.x),
                  planeClampDim(Qs.y - s0.y + offS.y, minPosition.y, maxPosition.y),
                  offS.z};
  out.translation = A.transformDirection(u);
  return out;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DRAG_PLANE_DRAG_HPP
