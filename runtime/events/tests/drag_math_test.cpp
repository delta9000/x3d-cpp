#include "doctest/doctest.h"
// drag_math_test.cpp — TDD for the three pure drag-sensor math headers
// (interaction layer). No node/System coupling: each header is a pure
// geometry function taking/returning plain SF* values.
// Spec basis (ISO/IEC 19775-1:2023):
//   PlaneSensor  §20.4.2 — tracking plane (Z=0 of sensor frame, coincident with
//                          the initial hit), translation_changed + per-component
//                          min/max clamp (min>max⇒unclamped; min==max⇒locked).
//   SphereSensor §20.4.3 — virtual sphere (radius = |initial hit|), relative
//                          rotation from p0_hat to p_hat, composed with offset.
//   CylinderSensor §20.4.1 — diskAngle decision (acute angle vs local Y) selects
//                          disk vs cylinder mode; rotation about Y; min/max clamp.
// Hand-computed expected geometry for each. Exit 0 on success, nonzero on fail.

#include "drag/CylinderDrag.hpp"
#include "drag/PlaneDrag.hpp"
#include "drag/SphereDrag.hpp"

#include "Mat4.hpp"

#include <cmath>
#include <numbers>
#include <string>

using namespace x3d::runtime;

namespace {

constexpr float kEps = 1e-4f;
bool feq(float a, float b) { return std::fabs(a - b) < kEps; }
bool veq(const SFVec3f &a, const SFVec3f &b) {
  return feq(a.x, b.x) && feq(a.y, b.y) && feq(a.z, b.z);
}
const SFRotation kNoAxis{0, 0, 1, 0}; // axisRotation default
// PlaneSensor
TEST_CASE("drag math: plane") {
  // Identity sensor frame (no axisRotation, parent = world identity).
  Mat4 frame = Mat4::identity();

  // Activation hit on the Z=0 plane at (1, 2, 0); tracking plane is z=0.
  SFVec3f p0{1.0f, 2.0f, 0.0f};

  // Per-motion: ray straight down -Z through (4, 5, 10) hits plane at (4,5,0).
  {
    Ray ray;
    ray.origin = SFVec3f{4.0f, 5.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    // default unclamped: min=(0,0) max=(-1,-1) -> min>max on both axes
    PlaneDragResult r =
        planeDrag(frame, kNoAxis, p0, ray, SFVec3f{0, 0, 0}, SFVec2f{0, 0},
                  SFVec2f{-1, -1});
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{4, 5, 0})), ("plane trackPoint unclamped"));
    // delta = (4-1, 5-2, 0) = (3,3,0); offset 0 -> translation (3,3,0)
    CHECK_MESSAGE((veq(r.translation, SFVec3f{3, 3, 0})), ("plane translation default-unclamped"));
  }

  // Offset pass-through (incl. offset.z): same hit, offset (10,20,7).
  {
    Ray ray;
    ray.origin = SFVec3f{4.0f, 5.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    PlaneDragResult r =
        planeDrag(frame, kNoAxis, p0, ray, SFVec3f{10, 20, 7}, SFVec2f{0, 0},
                  SFVec2f{-1, -1});
    // (3+10, 3+20, offset.z=7)
    CHECK_MESSAGE((veq(r.translation, SFVec3f{13, 23, 7})), ("plane offset incl z pass-through"));
  }

  // Per-component clamp: minPosition=(0,0) maxPosition=(2,2). delta (3,3,0)
  //     -> clamp both to 2.
  {
    Ray ray;
    ray.origin = SFVec3f{4.0f, 5.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    PlaneDragResult r =
        planeDrag(frame, kNoAxis, p0, ray, SFVec3f{0, 0, 0}, SFVec2f{0, 0},
                  SFVec2f{2, 2});
    CHECK_MESSAGE((veq(r.translation, SFVec3f{2, 2, 0})), ("plane both-axes clamped to max"));
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{4, 5, 0})), ("plane trackPoint still unclamped under clamp"));
  }

  // Line sensor: min==max on Y locks Y to that value; X free.
  {
    Ray ray;
    ray.origin = SFVec3f{4.0f, 5.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    // X: min0<max10 -> clamp delta.x=3 stays 3; Y: min==max==0 -> locked 0
    PlaneDragResult r =
        planeDrag(frame, kNoAxis, p0, ray, SFVec3f{0, 0, 0}, SFVec2f{0, 0},
                  SFVec2f{10, 0});
    CHECK_MESSAGE((veq(r.translation, SFVec3f{3, 0, 0})), ("plane line-sensor locks Y"));
  }

  // axisRotation 90deg about Z: the tracking frame's +X is the sensor's +Y.
  //     A line sensor along tracking X (Y locked) follows a +Y pointer move,
  //     and the outputs come back in the sensor's own frame.
  {
    SFRotation axis{0, 0, 1, static_cast<float>(std::numbers::pi) / 2.0f};
    SFVec3f p0r{0, 0, 0}; // press at the origin, on the plane z=0
    Ray ray;
    ray.origin = SFVec3f{0.0f, 1.0f, 10.0f}; // sensor +Y = tracking +X
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    PlaneDragResult r =
        planeDrag(frame, axis, p0r, ray, SFVec3f{0, 0, 0}, SFVec2f{0, 0},
                  SFVec2f{10, 0});
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{0, 1, 0})), ("plane axisRotation trackPoint in the sensor's frame"));
    CHECK_MESSAGE((veq(r.translation, SFVec3f{0, 1, 0})), ("plane axisRotation line sensor follows its axis"));

    // The same pointer move across the line (sensor +X = tracking -Y) is locked
    // out, and an offset in the sensor's frame is carried through the turn.
    ray.origin = SFVec3f{1.0f, 0.0f, 10.0f};
    r = planeDrag(frame, axis, p0r, ray, SFVec3f{0, 0.5f, 0.25f}, SFVec2f{0, 0},
                  SFVec2f{10, 0});
    CHECK_MESSAGE((veq(r.translation, SFVec3f{0, 0.5f, 0.25f})), ("plane axisRotation clamps in the tracking frame"));
  }
}
// SphereSensor
TEST_CASE("drag math: sphere") {
  Mat4 frame = Mat4::identity();

  // Activation hit at (0,0,2): radius 2, p0_hat = +Z.
  SFVec3f p0{0.0f, 0.0f, 2.0f};

  // Rotate 90deg: aim a ray at +X side of the sphere. Ray from (10,0,0)
  //     toward -X hits the sphere at (2,0,0). p_hat = +X. Rotation from +Z to
  //     +X is about -Y (right-handed) by 90deg... verify axis-angle.
  {
    Ray ray;
    ray.origin = SFVec3f{10.0f, 0.0f, 0.0f};
    ray.direction = SFVec3f{-1.0f, 0.0f, 0.0f};
    SFRotation offset{0, 1, 0, 0}; // identity
    SphereDragResult r = sphereDrag(frame, p0, ray, offset);
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{2, 0, 0})), ("sphere trackPoint on +X surface"));
    // cross(+Z,+X) = (0*0-1*0, 1*1-0*0, 0*0-0*1)... cross(z,x)= +Y? compute:
    // z=(0,0,1) x=(1,0,0): cross = (0*0-1*0, 1*1-0*0, 0*0-0*1) = (0,1,0)
    CHECK_MESSAGE((feq(std::fabs(r.rotation.angle), static_cast<float>(std::numbers::pi) / 2.0f)), ("sphere rotation angle 90deg"));
    // axis should be +Y (normalized)
    CHECK_MESSAGE((feq(r.rotation.x, 0) && feq(r.rotation.y, 1) && feq(r.rotation.z, 0)), ("sphere rotation axis +Y"));
  }

  // No motion (ray back to activation point) -> identity rotation.
  {
    Ray ray;
    ray.origin = SFVec3f{0.0f, 0.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    SFRotation offset{0, 1, 0, 0};
    SphereDragResult r = sphereDrag(frame, p0, ray, offset);
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{0, 0, 2})), ("sphere trackPoint back at p0"));
    CHECK_MESSAGE((feq(r.rotation.angle, 0.0f)), ("sphere identity rotation when no motion"));
  }

  // Offset composition: with no relative motion, rotation_changed == offset.
  {
    Ray ray;
    ray.origin = SFVec3f{0.0f, 0.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    SFRotation offset{0, 1, 0, static_cast<float>(std::numbers::pi) / 2.0f};
    SphereDragResult r = sphereDrag(frame, p0, ray, offset);
    CHECK_MESSAGE((feq(r.rotation.angle, static_cast<float>(std::numbers::pi) / 2.0f)), ("sphere offset passes through when no motion (angle)"));
    CHECK_MESSAGE((feq(std::fabs(r.rotation.y), 1.0f)), "sphere offset axis +Y");
  }
}
// CylinderSensor
TEST_CASE("drag math: cylinder") {
  Mat4 frame = Mat4::identity();
  const float diskAngle = static_cast<float>(std::numbers::pi) / 12.0f; // 15deg default

  // CYLINDER mode: bearing nearly perpendicular to Y (along -Z) so the
  //     acute angle to Y is ~90deg >= diskAngle. Activation hit at (2,0,0):
  //     radius 2, zero_vec = +X.
  {
    SFVec3f p0{2.0f, 0.0f, 0.0f};
    // bearing direction -Z, so acute angle to Y = 90deg -> CYLINDER
    SFVec3f bearingDir{0.0f, 0.0f, -1.0f};
    // current ray from (0,0,10) toward -Z hits cylinder x^2+z^2=4 at z=2 i.e (0,0,2)
    Ray ray;
    ray.origin = SFVec3f{0.0f, 0.0f, 10.0f};
    ray.direction = bearingDir;
    // unclamped default min0 max-1
    CylinderDragResult r =
        cylinderDrag(frame, kNoAxis, p0, bearingDir, ray, diskAngle, 0.0f, 0.0f, -1.0f);
    CHECK_MESSAGE((r.mode == CylinderMode::Cylinder), ("cylinder mode selected (perp bearing)"));
    // zero_vec +X, curr_vec at (0,0,2)->+Z. A right-handed rotation about +Y
    // carries +X to -Z, so +X to +Z is -pi/2 (cross(+X,+Z).y = -1).
    CHECK_MESSAGE((feq(r.rotation.angle, -static_cast<float>(std::numbers::pi) / 2.0f)), ("cylinder rotation -90deg about Y (right-handed)"));
    CHECK_MESSAGE((feq(r.rotation.x, 0) && feq(r.rotation.y, 1) && feq(r.rotation.z, 0)),
          "cylinder rotation axis +Y");
  }

  // DISK mode: bearing nearly parallel to Y (along -Y) so acute angle ~0 < diskAngle.
  {
    SFVec3f p0{1.0f, 0.0f, 0.0f}; // hit on Y=0 plane
    SFVec3f bearingDir{0.0f, -1.0f, 0.0f}; // parallel to Y -> DISK
    // current ray from (0,0,1) straight down -Y hits Y=0 plane at (0,0,1)
    Ray ray;
    ray.origin = SFVec3f{0.0f, 5.0f, 1.0f};
    ray.direction = SFVec3f{0.0f, -1.0f, 0.0f};
    CylinderDragResult r =
        cylinderDrag(frame, kNoAxis, p0, bearingDir, ray, diskAngle, 0.0f, 0.0f, -1.0f);
    CHECK_MESSAGE((r.mode == CylinderMode::Disk), ("disk mode selected (parallel bearing)"));
    // ref=+X(1,0,0), cur at (0,0,1)->+Z. angle -pi/2 about Y (same as above)
    CHECK_MESSAGE((feq(r.rotation.angle, -static_cast<float>(std::numbers::pi) / 2.0f)), ("disk rotation -90deg about Y (right-handed)"));
  }

  // The disk lies through the press point: a press at local Y=3 tracks on
  //     y=3, so the first nudge turns the knob by the nudge, not a jump.
  {
    SFVec3f p0{1.0f, 3.0f, 0.0f};          // activation hit with non-zero local Y
    SFVec3f bearingDir{0.0f, -1.0f, 0.0f}; // parallel to Y -> DISK
    Ray ray;
    ray.origin = SFVec3f{1.0f, 5.0f, -0.001f};
    ray.direction = SFVec3f{0.0f, -1.0f, 0.0f};
    CylinderDragResult r =
        cylinderDrag(frame, kNoAxis, p0, bearingDir, ray, diskAngle, 0.0f, 0.0f, -1.0f);
    CHECK_MESSAGE((r.mode == CylinderMode::Disk), ("disk mode selected"));
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{1.0f, 3.0f, -0.001f})), ("disk trackPoint on the plane through the press point"));
    CHECK_MESSAGE((std::fabs(r.rotation.angle) < 0.01f), ("a nudge turns the disk a little"));
  }

  // axisRotation 90deg about Z: the axis is the sensor's -X, and trackPoint
  //     and rotation_changed come back in the sensor's own frame.
  {
    const SFRotation axis{0, 0, 1, static_cast<float>(std::numbers::pi) / 2.0f};
    SFVec3f p0{0.0f, 0.0f, 2.0f};          // tracking (0,0,2): radius 2
    SFVec3f bearingDir{0.0f, -1.0f, 0.0f}; // across the axis -> CYLINDER
    Ray ray;
    ray.origin = SFVec3f{0.0f, 5.0f, 0.0f};
    ray.direction = SFVec3f{0.0f, -1.0f, 0.0f}; // meets the cylinder at (0,2,0)
    CylinderDragResult r =
        cylinderDrag(frame, axis, p0, bearingDir, ray, diskAngle, 0.0f, 0.0f, -1.0f);
    CHECK_MESSAGE((r.mode == CylinderMode::Cylinder), ("rotated: cylinder mode"));
    CHECK_MESSAGE((veq(r.trackPoint, SFVec3f{0.0f, 2.0f, 0.0f})), ("rotated: trackPoint in the sensor's frame"));
    CHECK_MESSAGE((veq(SFVec3f{r.rotation.x, r.rotation.y, r.rotation.z}, SFVec3f{-1, 0, 0})), ("rotated: axis is A*Y"));
    // +Z to +Y about -X is a right-handed quarter turn.
    CHECK_MESSAGE((feq(r.rotation.angle, static_cast<float>(std::numbers::pi) / 2.0f)), ("rotated: quarter turn"));
  }

  // Boundary: theta0 exactly == diskAngle -> CYLINDER (>= rule).
  {
    // bearing at exactly diskAngle from Y in the Y-Z plane.
    float a = diskAngle;
    SFVec3f bearingDir{0.0f, -std::cos(a), -std::sin(a)}; // acute angle to Y == a
    SFVec3f p0{2.0f, 0.0f, 0.0f};
    Ray ray;
    ray.origin = SFVec3f{0.0f, 0.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    CylinderDragResult r =
        cylinderDrag(frame, kNoAxis, p0, bearingDir, ray, diskAngle, 0.0f, 0.0f, -1.0f);
    CHECK_MESSAGE((r.mode == CylinderMode::Cylinder), ("boundary theta0==diskAngle -> cylinder"));
  }

  // min/max clamp in cylinder mode: clamp -90deg to minAngle = -0.5 rad.
  {
    SFVec3f p0{2.0f, 0.0f, 0.0f};
    SFVec3f bearingDir{0.0f, 0.0f, -1.0f};
    Ray ray;
    ray.origin = SFVec3f{0.0f, 0.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    // minAngle=-0.5, maxAngle=0.5 (min<max -> clamp). raw -pi/2 -> clamp to -0.5
    CylinderDragResult r =
        cylinderDrag(frame, kNoAxis, p0, bearingDir, ray, diskAngle, 0.0f, -0.5f, 0.5f);
    CHECK_MESSAGE((feq(r.rotation.angle, -0.5f)), ("cylinder rotation clamped to minAngle"));
  }

  // offset add (cylinder): offset 0.1 added to -pi/2, unclamped default.
  {
    SFVec3f p0{2.0f, 0.0f, 0.0f};
    SFVec3f bearingDir{0.0f, 0.0f, -1.0f};
    Ray ray;
    ray.origin = SFVec3f{0.0f, 0.0f, 10.0f};
    ray.direction = SFVec3f{0.0f, 0.0f, -1.0f};
    CylinderDragResult r =
        cylinderDrag(frame, kNoAxis, p0, bearingDir, ray, diskAngle, 0.1f, 0.0f, -1.0f);
    CHECK_MESSAGE((feq(r.rotation.angle, -static_cast<float>(std::numbers::pi) / 2.0f + 0.1f)), ("cylinder offset added to angle"));
  }
}

} // namespace


TEST_CASE("drag math: a small knob far away turns by the angle under the pointer") {
  const SFVec3f p0{0, 0, 0.05f}, bearing{0, 0, -1};
  const CylinderDragResult r =
      cylinderDrag(Mat4::identity(), kNoAxis, p0, bearing, Ray{{0.03f, 0, 100}, bearing},
                   0.26f, 0, 0, -1);
  REQUIRE(r.valid);
  CHECK(veq(r.trackPoint, SFVec3f{0.03f, 0, 0.04f}));
  CHECK(feq(r.rotation.angle, 0.6435011f)); // atan2(3, 4)
}

TEST_CASE("drag math: a singular frame or a plane behind the pointer is a miss") {
  const Mat4 flat = Mat4::scale(SFVec3f{1, 1, 0});
  Ray down;
  down.origin = SFVec3f{4, 5, 10};
  down.direction = SFVec3f{0, 0, -1};
  const PlaneDragResult p = planeDrag(flat, kNoAxis, SFVec3f{1, 2, 0}, down, SFVec3f{7, 8, 9},
                                      SFVec2f{0, 0}, SFVec2f{-1, -1});
  CHECK_FALSE(p.valid);
  CHECK(veq(p.translation, SFVec3f{7, 8, 9}));
  CHECK_FALSE(sphereDrag(flat, SFVec3f{0, 0, 1}, down, SFRotation{0, 0, 1, 0.5f}).valid);
  const CylinderDragResult c = cylinderDrag(flat, kNoAxis, SFVec3f{1, 0, 0}, SFVec3f{0, 0, -1}, down,
                                            0.26f, 0.5f, 0, -1);
  CHECK_FALSE(c.valid);
  CHECK(feq(c.rotation.angle, 0.5f));

  Ray up;
  up.origin = SFVec3f{4, 5, 10};
  up.direction = SFVec3f{0, 0, 1}; // the z=0 plane is behind the origin
  const PlaneDragResult behind = planeDrag(Mat4::identity(), kNoAxis, SFVec3f{1, 2, 0}, up,
                                           SFVec3f{0, 0, 0}, SFVec2f{0, 0}, SFVec2f{-1, -1});
  CHECK_FALSE(behind.valid);
}
