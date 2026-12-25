#include "doctest/doctest.h"
// interpolator_test.cpp
// Per-interpolator cascade tests for the interpolator-System family. Each test
// builds an interpolator node, registers its System (wiring the set_fraction
// handler), routes value_changed to a sink, then posts a fraction at 0, 0.5, 1,
// and one off-key value and asserts the emitted value reaches the sink. A final
// scene test drives several interpolators from one source fraction (fan-out) to
// prove they coexist in a single cascade.

#include "InterpolatorSystem.hpp"
#include "GeoPositionInterpolatorSystem.hpp"
#include "Interpolation.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator2D.hpp"
#include "x3d/nodes/NormalInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/GeoPositionInterpolator.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/nodes/PositionInterpolator2D.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"

#include <any>
#include <cmath>
#include <limits>
#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
constexpr float kEps = 1e-4f;
bool feq(float a, float b) { return std::fabs(a - b) <= kEps; }

// Drive one fraction through the interpolator and run the cascade. The
// interpolator's value_changed is read back off the node after the cascade
// settles (postEvent on value_changed updates the outputOnly field via the
// generated reflection set-thunk).
void post(X3DExecutionContext &ctx, X3DNode *interp, float fraction) {
  ctx.postEvent(interp, "set_fraction", std::any(SFFloat{fraction}));
  ctx.process();
}

// ScalarInterpolator
TEST_CASE("interpolator: scalar") {
  auto interp = std::make_shared<ScalarInterpolator>();
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFFloat{0.0f, 10.0f});

  X3DExecutionContext ctx;
  InterpolatorSystem<ScalarInterpolator, float> sys(
      [](const float &a, const float &b, float t) { return lerpf(a, b, t); });
  sys.attach(interp.get(), ctx);
  // Read value_changed back off the node after the cascade settles.

  post(ctx, interp.get(), 0.0f);
  CHECK_MESSAGE((feq(interp->getValue_changed(), 0.0f)), ("scalar f=0 -> 0"));
  post(ctx, interp.get(), 0.5f);
  CHECK_MESSAGE((feq(interp->getValue_changed(), 5.0f)), ("scalar f=0.5 -> 5"));
  post(ctx, interp.get(), 1.0f);
  CHECK_MESSAGE((feq(interp->getValue_changed(), 10.0f)), ("scalar f=1 -> 10"));
  post(ctx, interp.get(), 2.0f);
  CHECK_MESSAGE((feq(interp->getValue_changed(), 10.0f)), ("scalar f=2 (off-key) clamps to 10"));
}

TEST_CASE("interpolator: finite opposite-sign key values have finite scalar and vector midpoints") {
  constexpr float large = 2e38f;
  ScalarInterpolator scalar;
  scalar.setKey({0, 1});
  scalar.setKeyValue({-large, large});
  PositionInterpolator position;
  position.setKey({0, 1});
  position.setKeyValue({{-large, large, 2}, {large, -large, 4}});
  X3DExecutionContext ctx;
  InterpolatorSystem<ScalarInterpolator, float> scalars(lerpf);
  InterpolatorSystem<PositionInterpolator, SFVec3f> positions(lerpVec3);
  scalars.attach(&scalar, ctx);
  positions.attach(&position, ctx);
  post(ctx, &scalar, 0.5f);
  post(ctx, &position, 0.5f);
  CHECK(scalar.getValue_changed() == 0.0f);
  CHECK(position.getValue_changed() == SFVec3f{0, 0, 3});
  CHECK(lerpVec2({-large, large}, {large, -large}, 0.5f) == SFVec2f{0, 0});
}

// PositionInterpolator
TEST_CASE("interpolator: position") {
  auto interp = std::make_shared<PositionInterpolator>();
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFVec3f{SFVec3f{0, 0, 0}, SFVec3f{10, 20, 30}});

  X3DExecutionContext ctx;
  InterpolatorSystem<PositionInterpolator, SFVec3f> sys(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.5f);
  SFVec3f v = interp->getValue_changed();
  CHECK_MESSAGE((feq(v.x, 5) && feq(v.y, 10) && feq(v.z, 15)), ("position f=0.5 -> (5,10,15)"));
  post(ctx, interp.get(), -1.0f);
  v = interp->getValue_changed();
  CHECK_MESSAGE((feq(v.x, 0) && feq(v.y, 0) && feq(v.z, 0)), ("position f=-1 (off-key) clamps to front"));
}

TEST_CASE("interpolator: geo position") {
  auto origin = std::make_shared<GeoOrigin>();
  origin->setGeoSystemUnchecked(MFString{"GC"});
  origin->setGeoCoords(SFVec3d{6378137, 0, 0});
  origin->setRotateYUpUnchecked(true);
  auto interp = std::make_shared<GeoPositionInterpolator>();
  interp->setGeoOriginUnchecked(origin);
  interp->setKey(MFFloat{0, 1});
  interp->setKeyValue(MFVec3d{{0, 0, 0}, {0, 0.002, 0}});
  X3DExecutionContext ctx;
  GeoPositionInterpolatorSystem sys;
  sys.attach(interp.get(), ctx);
  post(ctx, interp.get(), 0.5f);
  const auto geoValue = interp->getGeovalue_changed();
  const auto world = interp->getValue_changed();
  SFVec3f expected;
  CHECK_MESSAGE((geo::toWorld(*interp, SFVec3d{0, 0.001, 0}, expected, ctx.geoProjection())), ("geo midpoint projects"));
  CHECK_MESSAGE((std::fabs(geoValue.x) < 1e-10 && std::fabs(geoValue.y - 0.001) < 1e-10), ("geo interpolator midpoint stays in geoSystem"));
  CHECK_MESSAGE((feq(world.x, expected.x) && feq(world.y, expected.y) && feq(world.z, expected.z)),
        "geo interpolator world output projects midpoint");
}

// PositionInterpolator2D
TEST_CASE("interpolator: position2d") {
  auto interp = std::make_shared<PositionInterpolator2D>();
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFVec2f{SFVec2f{0, 0}, SFVec2f{4, 8}});

  X3DExecutionContext ctx;
  InterpolatorSystem<PositionInterpolator2D, SFVec2f> sys(
      [](const SFVec2f &a, const SFVec2f &b, float t) { return lerpVec2(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.25f);
  SFVec2f v = interp->getValue_changed();
  CHECK_MESSAGE((feq(v.x, 1) && feq(v.y, 2)), ("position2D f=0.25 -> (1,2)"));
  post(ctx, interp.get(), 1.0f);
  v = interp->getValue_changed();
  CHECK_MESSAGE((feq(v.x, 4) && feq(v.y, 8)), ("position2D f=1 -> (4,8)"));
}

// ColorInterpolator: an achromatic key has no hue (19.4.1 interpolates in HSV).
TEST_CASE("interpolator: color towards white or black keeps the chromatic hue") {
  // Yellow (hue 60) to white (saturation 0): every step is a yellow tint, R == G.
  for (float t : {0.25f, 0.5f, 0.75f}) {
    const SFColor c = lerpColorHsv(SFColor{1, 1, 0}, SFColor{1, 1, 1}, t);
    CHECK(feq(c.r, 1));
    CHECK(feq(c.g, 1));
    CHECK(feq(c.b, t));
    const SFColor d = lerpColorHsv(SFColor{0.5f, 0.5f, 0.5f}, SFColor{0, 0, 1}, t);
    CHECK(feq(d.r, d.g)); // grey to blue passes through no red or green hue
  }
  // Blue to black stays on the blue hue: R == G, and the value halves.
  const SFColor k = lerpColorHsv(SFColor{0, 0, 1}, SFColor{0, 0, 0}, 0.5f);
  CHECK(feq(k.r, k.g));
  CHECK(feq(k.b, 0.5f));
}

TEST_CASE("interpolator: colors past the float range blend without a hue") {
  const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
  for (const float bad : {inf, -inf, nan, 3e38f, -3e38f})
    for (const SFColor &c : {SFColor{bad, 0, 1}, SFColor{0, bad, -bad}, SFColor{bad, bad, bad}})
      for (const float t : {0.0f, 0.5f, 1.0f}) {
        (void)lerpColorHsv(c, SFColor{0, 0, 1}, t); // UBSan checks the hue's cast
        (void)lerpColorHsv(SFColor{0, 1, 0}, c, t);
      }
  const SFColor grey = hsvToRgb(Hsv{nan, 1, 0.5f});
  CHECK(grey == SFColor{0.5f, 0.5f, 0.5f});
  const SFColor far = hsvToRgb(Hsv{360.0f * 16777216.0f, 1, 1}); // a whole number of turns: red
  CHECK(far == SFColor{1, 0, 0});
}

// ColorInterpolator (HSV)
TEST_CASE("interpolator: color") {
  auto interp = std::make_shared<ColorInterpolator>();
  // Red (hue 0) -> Green (hue 120). HSV midpoint is hue 60 = yellow (1,1,0).
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFColor{SFColor{1, 0, 0}, SFColor{0, 1, 0}});

  X3DExecutionContext ctx;
  InterpolatorSystem<ColorInterpolator, SFColor> sys(
      [](const SFColor &a, const SFColor &b, float t) { return lerpColorHsv(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.0f);
  SFColor c = interp->getValue_changed();
  CHECK_MESSAGE((feq(c.r, 1) && feq(c.g, 0) && feq(c.b, 0)), ("color f=0 -> red"));
  post(ctx, interp.get(), 0.5f);
  c = interp->getValue_changed();
  CHECK_MESSAGE((feq(c.r, 1) && feq(c.g, 1) && feq(c.b, 0)), ("color f=0.5 HSV midpoint red->green is yellow (1,1,0)"));
  post(ctx, interp.get(), 1.0f);
  c = interp->getValue_changed();
  CHECK_MESSAGE((feq(c.r, 0) && feq(c.g, 1) && feq(c.b, 0)), ("color f=1 -> green"));
}

TEST_CASE("interpolator: a small rotation has a unit quaternion and half the angle at its midpoint") {
  const SFRotation start{0, 0, 1, 0};
  for (float angle : {8e-5f, 1e-8f, 1e-10f}) {
    CAPTURE(angle);
    const SFRotation end{0, 0, 1, angle};
    const auto q = slerp(quatFromRotation(start), quatFromRotation(end), 0.5);
    CHECK(std::fabs(q.z * q.z + q.w * q.w - 1.0) < 1e-14);
    const auto half = slerpRotation(start, end, 0.5f);
    CHECK(half.z == 1.0f);
    CHECK(std::fabs(half.angle - angle * 0.5f) < 1e-6f * angle);
  }
}

// OrientationInterpolator (SLERP)
TEST_CASE("interpolator: orientation") {
  auto interp = std::make_shared<OrientationInterpolator>();
  // 0 rad -> pi/2 rad about +Z. Midpoint SLERP should be pi/4 about +Z.
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(
      MFRotation{SFRotation{0, 0, 1, 0.0f}, SFRotation{0, 0, 1, 1.5707963f}});

  X3DExecutionContext ctx;
  InterpolatorSystem<OrientationInterpolator, SFRotation> sys(
      [](const SFRotation &a, const SFRotation &b, float t) { return slerpRotation(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.5f);
  SFRotation r = interp->getValue_changed();
  CHECK_MESSAGE((feq(std::fabs(r.z), 1.0f)), ("orientation f=0.5 axis is +/-Z"));
  // Angle should be ~pi/4 (0.7853982). Axis sign may flip; compare magnitudes.
  float effective = (r.z >= 0) ? r.angle : -r.angle;
  CHECK_MESSAGE((feq(effective, 0.7853982f) || feq(r.angle, 0.7853982f)), ("orientation f=0.5 SLERP angle ~ pi/4"));
  post(ctx, interp.get(), 1.0f);
  r = interp->getValue_changed();
  CHECK_MESSAGE((feq(r.angle, 1.5707963f) && feq(std::fabs(r.z), 1.0f)), ("orientation f=1 -> pi/2 about Z"));
}

// CoordinateInterpolator (per-point linear)
TEST_CASE("interpolator: coordinate") {
  auto interp = std::make_shared<CoordinateInterpolator>();
  // 2 keys, 2 points each: row0=[(0,0,0),(1,1,1)] row1=[(10,0,0),(11,1,1)].
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFVec3f{SFVec3f{0, 0, 0}, SFVec3f{1, 1, 1},
                              SFVec3f{10, 0, 0}, SFVec3f{11, 1, 1}});

  X3DExecutionContext ctx;
  MultiInterpolatorSystem<CoordinateInterpolator, SFVec3f> sys(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.5f);
  MFVec3f v = interp->getValue_changed();
  CHECK_MESSAGE((v.size() == 2), ("coordinate emits 2 points"));
  CHECK_MESSAGE((feq(v[0].x, 5) && feq(v[0].y, 0) && feq(v[0].z, 0)), ("coordinate point0 f=0.5 -> (5,0,0)"));
  CHECK_MESSAGE((feq(v[1].x, 6) && feq(v[1].y, 1) && feq(v[1].z, 1)),
        "coordinate point1 f=0.5 -> (6,1,1)");
  post(ctx, interp.get(), 1.0f);
  v = interp->getValue_changed();
  CHECK_MESSAGE((v.size() == 2 && feq(v[0].x, 10) && feq(v[1].x, 11)), ("coordinate f=1 -> row1"));
}

// CoordinateInterpolator2D
TEST_CASE("interpolator: coordinate2d") {
  auto interp = std::make_shared<CoordinateInterpolator2D>();
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(
      MFVec2f{SFVec2f{0, 0}, SFVec2f{2, 2}, SFVec2f{4, 0}, SFVec2f{6, 2}});

  X3DExecutionContext ctx;
  MultiInterpolatorSystem<CoordinateInterpolator2D, SFVec2f> sys(
      [](const SFVec2f &a, const SFVec2f &b, float t) { return lerpVec2(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.5f);
  MFVec2f v = interp->getValue_changed();
  CHECK_MESSAGE((v.size() == 2), ("coordinate2D emits 2 points"));
  CHECK_MESSAGE((feq(v[0].x, 2) && feq(v[0].y, 0)), ("coordinate2D point0 f=0.5 -> (2,0)"));
  CHECK_MESSAGE((feq(v[1].x, 4) && feq(v[1].y, 2)), ("coordinate2D point1 f=0.5 -> (4,2)"));
}

// NormalInterpolator (SLERP on sphere)
TEST_CASE("interpolator: normal") {
  auto interp = std::make_shared<NormalInterpolator>();
  // 1 point: +X -> +Y. Midpoint SLERP is the unit bisector (~0.707,0.707,0).
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFVec3f{SFVec3f{1, 0, 0}, SFVec3f{0, 1, 0}});

  X3DExecutionContext ctx;
  MultiInterpolatorSystem<NormalInterpolator, SFVec3f> sys(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return slerpNormal(a, b, t); });
  sys.attach(interp.get(), ctx);

  post(ctx, interp.get(), 0.5f);
  MFVec3f v = interp->getValue_changed();
  CHECK_MESSAGE((v.size() == 1), ("normal emits 1 point"));
  float len = std::sqrt(v[0].x * v[0].x + v[0].y * v[0].y + v[0].z * v[0].z);
  CHECK_MESSAGE((feq(len, 1.0f)), ("normal f=0.5 stays unit length"));
  CHECK_MESSAGE((feq(v[0].x, 0.70710678f) && feq(v[0].y, 0.70710678f) && feq(v[0].z, 0)), ("normal f=0.5 -> unit bisector (0.707,0.707,0)"));
  post(ctx, interp.get(), 1.0f);
  v = interp->getValue_changed();
  CHECK_MESSAGE((feq(v[0].x, 0) && feq(v[0].y, 1) && feq(v[0].z, 0)), ("normal f=1 -> +Y"));
}

// Multi-interpolator scene: one source fraction fans out
// Proves several interpolator systems coexist in one context, each driven by
// the same posted fraction through the cascade (here posted directly to each
// set_fraction sink; in a real scene a TimeSensor would ROUTE to all of them).
TEST_CASE("interpolator: multi interpolator scene") {
  auto pos = std::make_shared<PositionInterpolator>();
  pos->setKey(MFFloat{0.0f, 1.0f});
  pos->setKeyValue(MFVec3f{SFVec3f{0, 0, 0}, SFVec3f{8, 0, 0}});

  auto sca = std::make_shared<ScalarInterpolator>();
  sca->setKey(MFFloat{0.0f, 1.0f});
  sca->setKeyValue(MFFloat{0.0f, 100.0f});

  auto col = std::make_shared<ColorInterpolator>();
  col->setKey(MFFloat{0.0f, 1.0f});
  col->setKeyValue(MFColor{SFColor{1, 0, 0}, SFColor{0, 1, 0}});

  X3DExecutionContext ctx;
  InterpolatorSystem<PositionInterpolator, SFVec3f> psys(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); });
  InterpolatorSystem<ScalarInterpolator, float> ssys(
      [](const float &a, const float &b, float t) { return lerpf(a, b, t); });
  InterpolatorSystem<ColorInterpolator, SFColor> csys(
      [](const SFColor &a, const SFColor &b, float t) { return lerpColorHsv(a, b, t); });
  psys.attach(pos.get(), ctx);
  ssys.attach(sca.get(), ctx);
  csys.attach(col.get(), ctx);

  // One fraction, three interpolators.
  float f = 0.25f;
  ctx.postEvent(pos.get(), "set_fraction", std::any(SFFloat{f}));
  ctx.postEvent(sca.get(), "set_fraction", std::any(SFFloat{f}));
  ctx.postEvent(col.get(), "set_fraction", std::any(SFFloat{f}));
  ctx.process();

  CHECK_MESSAGE((feq(pos->getValue_changed().x, 2.0f)), ("scene: position at f=0.25 -> x=2"));
  CHECK_MESSAGE((feq(sca->getValue_changed(), 25.0f)), "scene: scalar at f=0.25 -> 25");
  SFColor c = col->getValue_changed();
  CHECK_MESSAGE((feq(c.r, 1.0f) && c.g > 0.0f && feq(c.b, 0.0f)), ("scene: color at f=0.25 stays on red->green HSV arc"));
}

} // namespace

