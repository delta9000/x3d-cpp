// CylinderDrag.hpp — pure CylinderSensor drag math (ISO/IEC 19775-1:2023
// §20.4.1 + drag-sensor common §20.2.2). No node/System coupling.
// Frames: the sensor's own frame is its parent group's (`localFrame`, built by
// the caller); the tracking frame is that frame turned by axisRotation (A), so
// its +Y is the sensor's axis. Inputs and outputs are in the sensor's own
// frame; the surfaces and angles are measured in the tracking frame
// (p_s = A^-1 * p):
//   Mode (frozen at activation):
//     theta0 = acute angle between the activation bearing and the axis
//     theta0 <  diskAngle -> DISK; theta0 >= diskAngle -> CYLINDER.
//   DISK: virtual surface = the plane normal to the axis through the press
//     point (y = p0_s.y); angle about +Y from p0_s.xz to Q_s.xz.
//   CYLINDER: radius r = |p0_s.xz|; intersect the infinite cylinder
//     x^2+z^2=r^2; same XZ angle measure.
//   raw = dAngle + offset; clamp: minAngle<=maxAngle -> clamp; else unclamped.
//   rotation_changed = SFRotation(A*(0,1,0), clamped); trackPoint = A * Q_s.
// So a rotated sensor's rotation turns about its axis as a Transform beside
// it sees it, and a drag starts from the press point, whatever its height.
// Caller passes the activation bearing direction (`bearingDir`, sensor's own
// frame) for the once-only mode decision, and the current world `ray` for the
// per-motion intersection.
#ifndef X3D_RUNTIME_DRAG_CYLINDER_DRAG_HPP
#define X3D_RUNTIME_DRAG_CYLINDER_DRAG_HPP

#include "Mat4.hpp" // Mat4, SFVec3f, SFRotation
#include "Ray.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime {

enum class CylinderMode { Disk, Cylinder };

struct CylinderDragResult {
  SFVec3f trackPoint{0, 0, 0};     // unclamped surface intersection, sensor's own frame
  SFRotation rotation{0, 1, 0, 0}; // rotation_changed: the sensor axis, clamped angle
  CylinderMode mode = CylinderMode::Cylinder;
  bool valid = true;               // false if the bearing missed the surface
};

// Decide disk vs cylinder from the activation bearing direction (tracking frame).
inline CylinderMode cylinderModeFor(const SFVec3f &bearingDirLocal,
                                    float diskAngle) {
  float len = std::sqrt(bearingDirLocal.x * bearingDirLocal.x +
                        bearingDirLocal.y * bearingDirLocal.y +
                        bearingDirLocal.z * bearingDirLocal.z);
  float ny = (len > 1e-12f) ? bearingDirLocal.y / len : 0.0f;
  float theta0 = std::acos(std::min(1.0f, std::fabs(ny))); // acute, [0,pi/2]
  // Spec rule: theta0 < diskAngle -> DISK; theta0 >= diskAngle -> CYLINDER.
  // A small angular epsilon makes the boundary deterministic: an input AT
  // diskAngle (whose acute angle round-trips through normalize()+acos() with
  // ~1e-7 float drift) selects CYLINDER, honoring the ">=" side of the rule.
  constexpr float kAngleEps = 1e-5f;
  return (theta0 < diskAngle - kAngleEps) ? CylinderMode::Disk
                                          : CylinderMode::Cylinder;
}

// cylinderDrag — one pointer-motion evaluation.
//   localFrame: world matrix of the sensor's parent group.
//   axisRotation: the sensor's axisRotation (frozen at activation by the caller).
//   p0: activation hit in the sensor's own frame.
//   bearingDir: activation bearing direction (sensor's own frame) — mode decision.
//   worldRay: current bearing in world space.
//   diskAngle: disk/cylinder threshold (rad).
//   offset: SFFloat angle accumulator (added to the relative angle).
//   minAngle/maxAngle: clamp bounds (minAngle>maxAngle => unclamped).
inline CylinderDragResult
cylinderDrag(const Mat4 &localFrame, const SFRotation &axisRotation,
             const SFVec3f &p0, const SFVec3f &bearingDir, const Ray &worldRay,
             float diskAngle, float offset, float minAngle, float maxAngle) {
  CylinderDragResult out;
  const Mat4 A = Mat4::rotation(axisRotation);
  const Mat4 Ainv = A.inverse(); // a rotation: always invertible
  const SFVec3f axis = A.transformDirection(SFVec3f{0.0f, 1.0f, 0.0f});
  out.mode = cylinderModeFor(Ainv.transformDirection(bearingDir), diskAngle);

  // A singular sensor frame (zero scale) has no virtual cylinder to drag on.
  const auto inv = localFrame.tryInverse();
  if (!inv) {
    out.valid = false;
    out.trackPoint = p0;
    out.rotation = SFRotation{axis.x, axis.y, axis.z, offset};
    return out;
  }
  const SFVec3f O = Ainv.transformDirection(inv->transformPoint(worldRay.origin));
  const SFVec3f D = Ainv.transformDirection(inv->transformDirection(worldRay.direction));
  const SFVec3f p0Local = Ainv.transformDirection(p0); // tracking frame

  // zero/reference vector: p0 projected onto XZ. Guard r=0 degenerate.
  const float refLen = std::sqrt(p0Local.x * p0Local.x + p0Local.z * p0Local.z);
  SFVec3f ref = (refLen > 1e-9f)
                    ? SFVec3f{p0Local.x / refLen, 0.0f, p0Local.z / refLen}
                    : SFVec3f{1.0f, 0.0f, 0.0f}; // fallback direction

  SFVec3f Q{0, 0, 0};
  bool hit = false;

  if (out.mode == CylinderMode::Disk) {
    // §20.4.1: in disk mode the geometry is an infinitely large disk normal
    // to the axis. It lies through the press point, so the drag starts where
    // the pointer is: on the Y=0 plane a press above it would jump.
    if (std::fabs(D.y) > 1e-9f) {
      float t = (p0Local.y - O.y) / D.y;
      if (t >= 0.0f) {
        Q = SFVec3f{O.x + t * D.x, O.y + t * D.y, O.z + t * D.z};
        hit = true;
      }
    }
  } else {
    // Infinite cylinder x^2 + z^2 = r^2, r = refLen.
    const float r = refLen;
    const float a = D.x * D.x + D.z * D.z;
    if (a > 1e-12f && r > 1e-9f) {
      const float b = 2.0f * (O.x * D.x + O.z * D.z);
      const float c = O.x * O.x + O.z * O.z - r * r;
      const float disc = b * b - 4.0f * a * c;
      if (disc >= 0.0f) {
        const float sq = std::sqrt(disc);
        const float t1 = (-b - sq) / (2.0f * a);
        const float t2 = (-b + sq) / (2.0f * a);
        // Smallest non-negative t.
        float t = -1.0f;
        if (t1 >= 0.0f) t = t1;
        else if (t2 >= 0.0f) t = t2;
        if (t >= 0.0f) {
          Q = SFVec3f{O.x + t * D.x, O.y + t * D.y, O.z + t * D.z};
          hit = true;
        }
      }
    }
  }

  if (!hit) {
    // Bearing missed the virtual surface: spec permits implementation-defined
    // handling; flag invalid + hold offset so the System can decide.
    out.valid = false;
    out.trackPoint = p0;
    out.rotation = SFRotation{axis.x, axis.y, axis.z, offset};
    return out;
  }

  out.trackPoint = A.transformDirection(Q); // unclamped

  // Current vector projected onto XZ.
  const float curLen = std::sqrt(Q.x * Q.x + Q.z * Q.z);
  SFVec3f cur = (curLen > 1e-9f) ? SFVec3f{Q.x / curLen, 0.0f, Q.z / curLen}
                                 : ref;

  // Right-handed angle about +Y from ref to cur: the Y component of
  // cross(ref, cur) = ref.z*cur.x - ref.x*cur.z. A positive rotation about +Y
  // carries +Z toward +X (and +X toward -Z).
  const float cross2d = ref.z * cur.x - ref.x * cur.z;
  const float dot2d = ref.x * cur.x + ref.z * cur.z;
  const float dAngle = std::atan2(cross2d, dot2d);

  float raw = dAngle + offset;
  float clamped = (minAngle <= maxAngle) ? std::clamp(raw, minAngle, maxAngle)
                                         : raw;
  out.rotation = SFRotation{axis.x, axis.y, axis.z, clamped};
  return out;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DRAG_CYLINDER_DRAG_HPP
