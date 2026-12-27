#include "doctest/doctest.h"
// Empty keys suppress events (§19.3.1); spline/orientation systems emit on inputs (§19.4.10-13).
// Expected values use the normative §19.2.4 Hermite basis and §19.4.4 easing algorithm.

#include "Interpolation.hpp"
#include "InterpolatorSystem.hpp"
#include "SplineInterpolatorSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "NurbsInterpolatorSystem.hpp"

#include "x3d/nodes/EaseInEaseOut.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator.hpp"
#include "x3d/nodes/SplineScalarInterpolator.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/NurbsPositionInterpolator.hpp"
#include "x3d/nodes/NurbsOrientationInterpolator.hpp"
#include "x3d/nodes/NurbsSurfaceInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"

#include "X3DDocument.hpp" // out-of-line Scene::addRootNode definition
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d;
using namespace x3d::runtime;

namespace {

constexpr float kEps = 1e-4f;
bool feq(float a, float b) { return std::fabs(a - b) <= kEps; }

void post(X3DExecutionContext &ctx, X3DNode *n, float fraction) {
  ctx.postEvent(n, "set_fraction", std::any(SFFloat{fraction}));
  ctx.process();
}

// empty key emits no event
TEST_CASE("interpolator conformance: empty key no event") {
  auto interp = std::make_shared<ScalarInterpolator>();
  interp->setKey(MFFloat{});                 // empty key
  interp->setKeyValue(MFFloat{1.0f, 2.0f});  // non-empty values

  X3DExecutionContext ctx;
  InterpolatorSystem<ScalarInterpolator, float> sys(
      [](const float &a, const float &b, float t) { return lerpf(a, b, t); });
  sys.attach(interp.get(), ctx);
  std::vector<double> outputTimes;
  ctx.addFieldWriteListener([&](const FieldAddress &address) {
    if (address.node == interp.get() && address.field == "value_changed")
      outputTimes.push_back(ctx.now());
  });

  ctx.postEvent(interp.get(), "set_fraction", SFFloat{0.5f});
  ctx.tick(3.0);
  CHECK(outputTimes.empty());

  ctx.postEvent(interp.get(), "set_key", MFFloat{0.0f, 1.0f});
  ctx.tick(4.0);
  REQUIRE(interp->getKey().size() == 2);
  CHECK(outputTimes.empty());

  ctx.postEvent(interp.get(), "set_fraction", SFFloat{0.5f});
  ctx.tick(5.0);
  CHECK(outputTimes == std::vector<double>{5.0});
  CHECK(feq(interp->getValue_changed(), 1.5f));
}

TEST_CASE("interpolator conformance: repeated keys have the specified one-sided limits") {
  ScalarInterpolator node;
  node.setKey({0, 0, 1, 1, 1, 2, 2});
  node.setKeyValue({0, 1, 4, 8, 12, 16, 25});
  X3DExecutionContext ctx;
  InterpolatorSystem<ScalarInterpolator, float> sys(lerpf);
  sys.attach(&node, ctx);
  constexpr float delta = 1.0f / 1024;
  for (const auto &unboundPair : {
      std::pair{-delta, 0.0f}, std::pair{delta, 1 + 3 * delta},
      std::pair{1 - delta, 4 - 3 * delta}, std::pair{1 + delta, 12 + 4 * delta},
      std::pair{2 - delta, 16 - 4 * delta}, std::pair{2 + delta, 25.0f},
  }) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &fraction = std::get<0>(unboundPair);
    const auto &expected = std::get<1>(unboundPair);
    CAPTURE(fraction);
    post(ctx, &node, fraction);
    CHECK(node.getValue_changed() == doctest::Approx(expected));
  }
  for (const auto &unboundPair : {std::array{0.0f, 0.0f, 1.0f},
      std::array{1.0f, 4.0f, 12.0f}, std::array{2.0f, 16.0f, 25.0f}}) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &key = std::get<0>(unboundPair);
    const auto &left = std::get<1>(unboundPair);
    const auto &right = std::get<2>(unboundPair);
    CAPTURE(key);
    post(ctx, &node, key);
    const auto value = node.getValue_changed();
    CHECK((value == left || value == right));
  }
}

// SplineScalarInterpolator (Hermite)
TEST_CASE("interpolator conformance: spline scalar") {
  // 2 keys, no keyVelocity, not closed -> endpoint tangents zero.
  // seg0 mid (s=0.5): v = h01*10 = 0.5*10 = 5.  s=0.25: h01(0.25)*10 = 1.5625.
  auto sp = std::make_shared<SplineScalarInterpolator>();
  sp->setKey(MFFloat{0.0f, 1.0f});
  sp->setKeyValue(MFFloat{0.0f, 10.0f});

  X3DExecutionContext ctx;
  SplineInterpolatorSystem<SplineScalarInterpolator, float> sys;
  sys.attach(sp.get(), ctx);

  post(ctx, sp.get(), 0.0f);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 0.0f)), ("spline scalar f=0 -> v0=0"));
  post(ctx, sp.get(), 1.0f);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 10.0f)), ("spline scalar f=1 -> v1=10"));
  post(ctx, sp.get(), 0.25f);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 1.5625f)), ("spline scalar f=0.25 -> 1.5625 (zero-tangent Hermite, != linear 2.5)"));
  post(ctx, sp.get(), 0.5f);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 5.0f)), ("spline scalar f=0.5 -> 5.0"));

  // 3 keys [0,1,2] values [0,10,30], no velocity. Interior tangent T1=(30-0)/2=15.
  // seg0 mid: h01*10 + h11*15 = 5 + (-0.125)*15 = 3.125.
  // seg1 mid: h00*10 + h01*30 + h10*15 = 5 + 15 + 1.875 = 21.875.
  auto sp3 = std::make_shared<SplineScalarInterpolator>();
  sp3->setKey(MFFloat{0.0f, 1.0f, 2.0f});
  sp3->setKeyValue(MFFloat{0.0f, 10.0f, 30.0f});
  SplineInterpolatorSystem<SplineScalarInterpolator, float> sys3;
  X3DExecutionContext ctx3;
  sys3.attach(sp3.get(), ctx3);
  post(ctx3, sp3.get(), 0.5f);
  CHECK_MESSAGE((feq(sp3->getValue_changed(), 3.125f)), ("spline scalar 3-key seg0 mid -> 3.125"));
  post(ctx3, sp3.get(), 1.0f);
  CHECK_MESSAGE((feq(sp3->getValue_changed(), 10.0f)), ("spline scalar 3-key f=1 (key1) -> 10"));
  post(ctx3, sp3.get(), 1.5f);
  CHECK_MESSAGE((feq(sp3->getValue_changed(), 21.875f)), ("spline scalar 3-key seg1 mid -> 21.875"));
}

// author keyVelocity (size==2 endpoint form)
TEST_CASE("interpolator conformance: spline scalar velocity") {
  // keyVelocity size 2 -> first = vel of first key, second = vel of last key.
  // Endpoints specified -> T0_0 = 2, T1_1 = 3 (raw, no F scaling).
  // seg0 mid: h01*10 + h10*2 + h11*3 = 5 + 0.125*2 + (-0.125)*3 = 4.875.
  auto sp = std::make_shared<SplineScalarInterpolator>();
  sp->setKey(MFFloat{0.0f, 1.0f});
  sp->setKeyValue(MFFloat{0.0f, 10.0f});
  sp->setKeyVelocity(MFFloat{2.0f, 3.0f});

  X3DExecutionContext ctx;
  SplineInterpolatorSystem<SplineScalarInterpolator, float> sys;
  sys.attach(sp.get(), ctx);
  post(ctx, sp.get(), 0.5f);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 4.875f)), ("spline scalar keyVelocity[2,3] seg0 mid -> 4.875"));
}

TEST_CASE("normalized spline velocities depend only on direction") {
  // §19.2.3–4. The chord length is 8. At the midpoint h10 = 1/8
  // and h11 = -1/8, so opposite normalized tangents contribute 2.
  const MFFloat key{0, 1};
  const MFVec3f points{{0, 0, 0}, {8, 0, 0}};
  for (float m : {1.f, 1.e-13f, 1.e20f, 2.e-38f}) {
    CAPTURE(m);
    const MFVec3f velocity{{0, m, 0}, {0, -m, 0}};
    const auto p = hermiteSpline(key, points, velocity, false, true, 0.5f);
    CHECK(p.x == doctest::Approx(4));
    CHECK(p.y == doctest::Approx(2));
    CHECK(p.z == 0);
    const MFVec2f points2{{0, 0}, {8, 0}}, velocity2{{0, m}, {0, -m}};
    CHECK(hermiteSpline(key, points2, velocity2, false, true, 0.5f).y == doctest::Approx(2));
    CHECK(hermiteSpline<float>(key, {0, 8}, {m, -m}, false, true, 0.5f) == doctest::Approx(6));
  }
  CHECK(hermiteSpline<float>(key, {0, 8}, {0, 0}, false, true, 0.5f) == 4);
  CHECK(hermiteSpline<float>(key, {0, 8}, {1, -1}, false, false, 0.5f) == 4.25f);
}

// SplinePositionInterpolator (per-component Hermite)
TEST_CASE("interpolator conformance: spline position") {
  // Each component interpolates independently with the same Hermite math as the
  // scalar 2-key zero-tangent case scaled by the component end value.
  auto sp = std::make_shared<SplinePositionInterpolator>();
  sp->setKey(MFFloat{0.0f, 1.0f});
  sp->setKeyValue(MFVec3f{SFVec3f{0, 0, 0}, SFVec3f{10, 20, 40}});

  X3DExecutionContext ctx;
  SplineInterpolatorSystem<SplinePositionInterpolator, SFVec3f> sys;
  sys.attach(sp.get(), ctx);
  post(ctx, sp.get(), 0.25f); // h01(0.25)=0.15625 -> (1.5625, 3.125, 6.25)
  SFVec3f v = sp->getValue_changed();
  CHECK_MESSAGE((feq(v.x, 1.5625f) && feq(v.y, 3.125f) && feq(v.z, 6.25f)), ("spline position f=0.25 -> (1.5625,3.125,6.25)"));
  post(ctx, sp.get(), 1.0f);
  v = sp->getValue_changed();
  CHECK_MESSAGE((feq(v.x, 10) && feq(v.y, 20) && feq(v.z, 40)), ("spline position f=1 -> v1"));
}

// empty-key guard applies to spline systems too
TEST_CASE("interpolator conformance: spline empty key") {
  auto sp = std::make_shared<SplineScalarInterpolator>();
  sp->setKey(MFFloat{});
  sp->setKeyValue(MFFloat{1.0f, 2.0f});
  X3DExecutionContext ctx;
  SplineInterpolatorSystem<SplineScalarInterpolator, float> sys;
  sys.attach(sp.get(), ctx);
  sp->emitValue_changed(SFFloat{77.0f});
  post(ctx, sp.get(), 0.5f);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 77.0f)), ("spline empty key: no value_changed (sentinel kept)"));
}

// SquadOrientationInterpolator
TEST_CASE("interpolator conformance: squad") {
  // N=2 squad reduces to plain SLERP (a0=q0, a1=q1). Mid of 0->pi/2 about Z is
  // pi/4 about Z.
  auto sq = std::make_shared<SquadOrientationInterpolator>();
  sq->setKey(MFFloat{0.0f, 1.0f});
  sq->setKeyValue(MFRotation{SFRotation{0, 0, 1, 0.0f}, SFRotation{0, 0, 1, 1.5707963f}});

  X3DExecutionContext ctx;
  SquadOrientationInterpolatorSystem sys;
  sys.attach(sq.get(), ctx);

  post(ctx, sq.get(), 0.0f);
  SFRotation r = sq->getValue_changed();
  CHECK_MESSAGE((feq(r.angle, 0.0f) || feq(std::fabs(r.z), 1.0f)), ("squad f=0 -> q0 (angle 0)"));
  post(ctx, sq.get(), 1.0f);
  r = sq->getValue_changed();
  CHECK_MESSAGE((feq(r.angle, 1.5707963f) && feq(std::fabs(r.z), 1.0f)), ("squad f=1 -> pi/2 about Z"));
  post(ctx, sq.get(), 0.5f);
  r = sq->getValue_changed();
  float eff = (r.z >= 0) ? r.angle : -r.angle;
  CHECK_MESSAGE((feq(std::fabs(r.z), 1.0f) && (feq(eff, 0.7853982f) || feq(r.angle, 0.7853982f))), ("squad N=2 f=0.5 reduces to SLERP -> pi/4 about Z"));

  // §19.2.4 normalizes keyVelocity values, and this node has none: the turn is
  // the same with the flag set, here a steady one.
  auto norm = std::make_shared<SquadOrientationInterpolator>();
  norm->setKey(MFFloat{0.0f, 1.0f, 2.0f, 3.0f});
  norm->setKeyValue(MFRotation{SFRotation{0,0,1,0}, SFRotation{0,0,1,0.5f}, SFRotation{0,0,1,1.0f},
                               SFRotation{0,0,1,1.5f}});
  norm->setNormalizeVelocity(true);
  SquadOrientationInterpolatorSystem ns; ns.attach(norm.get(), ctx);
  post(ctx, norm.get(), 1.5f);
  CHECK_MESSAGE((feq(norm->getValue_changed().angle, 0.75f)), ("Squad normalizeVelocity leaves a steady turn steady"));

  // N=3 sanity: 0 -> 90 -> 0 about Z. f=1 lands on the middle key exactly.
  auto sq3 = std::make_shared<SquadOrientationInterpolator>();
  sq3->setKey(MFFloat{0.0f, 1.0f, 2.0f});
  sq3->setKeyValue(MFRotation{SFRotation{0, 0, 1, 0.0f}, SFRotation{0, 0, 1, 1.5707963f},
                              SFRotation{0, 0, 1, 0.0f}});
  X3DExecutionContext ctx3;
  SquadOrientationInterpolatorSystem sys3;
  sys3.attach(sq3.get(), ctx3);
  post(ctx3, sq3.get(), 1.0f);
  r = sq3->getValue_changed();
  CHECK_MESSAGE((feq(r.angle, 1.5707963f) && feq(std::fabs(r.z), 1.0f)), ("squad N=3 f=1 -> key1 (pi/2 Z)"));
  post(ctx3, sq3.get(), 0.5f);
  r = sq3->getValue_changed();
  float len = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
  CHECK_MESSAGE((feq(std::fabs(r.z), 1.0f) || len < kEps), ("squad N=3 f=0.5 axis about Z (finite unit)"));
}

TEST_CASE("Hermite locates late spans, duplicate keys and the last available value") {
  MFFloat keys(16000);
  MFVec3f values(15999);
  for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = static_cast<float>(i);
  for (std::size_t i = 0; i < values.size(); ++i) values[i].x = keys[i];
  auto sample = [&](float t) { return hermiteSpline(keys, values, {}, false, false, t).x; };
  CHECK(feq(sample(15001.5f), 15001.5f));
  CHECK(sample(15998.5f) == values.back().x);
  keys[15002] = keys[15001];
  CHECK(sample(15001) == values[15002].x);
  CHECK(sample(std::numeric_limits<float>::quiet_NaN()) == values.front().x);
}

TEST_CASE("Squad keeps a steady turn through wrapped heading keys") {
  constexpr float pi = 3.14159265f;
  const MFFloat keys{0, 1, 2, 3};
  for (float direction : {-1.0f, 1.0f}) {
    for (float wrap : {pi, 2 * pi}) {
      // Express the second half of a uniform turn one revolution away.
      // This flips quaternion signs both inside and beside the active span.
      MFRotation values;
      for (int i = 0; i < 4; ++i) {
        const float angle = wrap + 0.2f * (i - 1.5f) - (i >= 2 ? 2 * pi : 0);
        values.push_back({0, 1, 0, direction * angle});
      }
      for (float t : {0.25f, 0.75f, 1.25f, 1.5f, 1.75f, 2.25f, 2.75f}) {
        const auto r = squadOrientation(keys, values, t);
        const float heading = direction * (wrap + 0.2f * (t - 1.5f));
        // The equivalent axis-angle may use either sign for the axis.
        CHECK(feq(r.y * std::sin(r.angle), std::sin(heading)));
        CHECK(feq(std::cos(r.angle), std::cos(heading)));
      }
    }
  }
}

TEST_CASE("Squad uses local cubic controls late in a long track") {
  MFFloat keys(16000);
  for (std::size_t i = 0; i < keys.size(); ++i) keys[i] = static_cast<float>(i);
  MFRotation values(keys.size(), {1, 0, 0, 2});
  values[15000] = {0, 0, 1, 0};
  values[15001] = {0, 0, 1, 0.2f};
  values[15002] = {0, 0, 1, 0.8f};
  values[15003] = {0, 0, 1, 1.6f};
  // The control angles are 0.1 and 0.75. Blend their midpoint equally
  // with the keys' midpoint at s = 1/2.
  const auto r = squadOrientation(keys, values, 15001.5f);
  CHECK(feq(r.z * r.angle, 0.4625f));
}

TEST_CASE("Squad bounds the search to available key-value pairs") {
  const MFRotation values{{0, 1, 0, 0}, {0, 1, 0, 0.2f}, {0, 1, 0, 0.6f}, {0, 1, 0, 1}};
  CHECK(feq(squadOrientation({0, 1, 1, 2}, values, 1).angle, 0.6f));
  CHECK(squadOrientation({0, 1, 2}, values, 3) == values[2]);
  CHECK(squadOrientation({0, 1, 2, 3, 4}, values, 3.5f) == values.back());
  const float nan = std::numeric_limits<float>::quiet_NaN();
  CHECK(std::isfinite(squadOrientation({0, nan, 1}, values, 0.25f).angle));
  CHECK(std::isfinite(squadOrientation({0, 2, 1, 3}, values, 1.5f).angle));
  CHECK(std::isfinite(squadOrientation({0, 1, 2}, values, nan).angle));
}

// EaseInEaseOut (§19.4.4 algorithm)
TEST_CASE("interpolator conformance: ease in ease out") {
  // key=[0,1]; easeInEaseOut pairs are (easeIn, easeOut).
  // seg0: e_out = easeInEaseOut[0].y = 0.4; e_in = easeInEaseOut[1].x = 0.3.
  // S=0.7; t = 1/(2-0.4-0.3) = 0.7692308.
  auto ee = std::make_shared<EaseInEaseOut>();
  ee->setKey(MFFloat{0.0f, 1.0f});
  ee->setEaseInEaseOut(MFVec2f{SFVec2f{0.0f, 0.4f}, SFVec2f{0.3f, 0.0f}});

  X3DExecutionContext ctx;
  EaseInEaseOutSystem sys;
  sys.attach(ee.get(), ctx);

  // u=0.2 < e_out: (t/e_out)*u^2 = 1.923077*0.04 = 0.0769231 (global == local here).
  ctx.postEvent(ee.get(), "set_fraction", std::any(SFFloat{0.2f}));
  ctx.process();
  CHECK_MESSAGE((feq(ee->getModifiedFraction_changed(), 0.0769231f)), ("ease u=0.2 (easeOut region) -> 0.0769231"));
  // u=0.5 in [e_out, 1-e_in]: t*(2u - e_out) = 0.7692308*0.6 = 0.4615385.
  ctx.postEvent(ee.get(), "set_fraction", std::any(SFFloat{0.5f}));
  ctx.process();
  CHECK_MESSAGE((feq(ee->getModifiedFraction_changed(), 0.4615385f)), ("ease u=0.5 (constant-speed region) -> 0.4615385"));
  // u=0.8 > 1-e_in: 1 - (t*(1-u)^2)/e_in = 1 - 0.0307692/0.3 = 0.8974359.
  ctx.postEvent(ee.get(), "set_fraction", std::any(SFFloat{0.8f}));
  ctx.process();
  CHECK_MESSAGE((feq(ee->getModifiedFraction_changed(), 0.8974359f)), ("ease u=0.8 (easeIn region) -> 0.8974359"));
}

TEST_CASE("interpolator conformance: ease in ease out scaled") {
  // S>1 path: e_out=0.8, e_in=0.6 -> S=1.4 -> scale both by S:
  // e_out=0.5714286, e_in=0.4285714; t = 1/(2-1) = 1.0.
  // u=0.3 < e_out: (1/0.5714286)*0.09 = 1.75*0.09 = 0.1575.
  auto ee = std::make_shared<EaseInEaseOut>();
  ee->setKey(MFFloat{0.0f, 1.0f});
  ee->setEaseInEaseOut(MFVec2f{SFVec2f{0.0f, 0.8f}, SFVec2f{0.6f, 0.0f}});
  X3DExecutionContext ctx;
  EaseInEaseOutSystem sys;
  sys.attach(ee.get(), ctx);
  ctx.postEvent(ee.get(), "set_fraction", std::any(SFFloat{0.3f}));
  ctx.process();
  CHECK_MESSAGE((feq(ee->getModifiedFraction_changed(), 0.1575f)), ("ease S>1 scaled, u=0.3 -> 0.1575"));
}

// attachInterpolators production wiring
TEST_CASE("ease out with zero ease in stays finite next to the end key") {
  EaseInEaseOut ease;
  ease.setKey(MFFloat{-1.0f, 1.0f});
  ease.setEaseInEaseOut(MFVec2f{{0.0f, 0.25f}, {0.0f, 0.0f}});
  X3DExecutionContext ctx;
  EaseInEaseOutSystem sys;
  sys.attach(&ease, ctx);

  // The normalized local fraction rounds to 1 even though the input is
  // strictly below the last key.
  post(ctx, &ease, std::nextafter(1.0f, 0.0f));
  CHECK(feq(ease.getModifiedFraction_changed(), 1.0f));
}

TEST_CASE("interpolator conformance: attach interpolators production") {
  // Build a scene with a core interpolator and a spline interpolator, wire only
  // through attachInterpolators (no manual per-node attach), and assert both emit.
  auto sca = createX3DNode("ScalarInterpolator");
  for (auto &f : sca->fields()) {
    if (f.x3dName == "key" && f.set) f.set(*sca, std::any(MFFloat{0.0f, 1.0f}));
    if (f.x3dName == "keyValue" && f.set) f.set(*sca, std::any(MFFloat{0.0f, 100.0f}));
  }
  auto spl = createX3DNode("SplinePositionInterpolator");
  for (auto &f : spl->fields()) {
    if (f.x3dName == "key" && f.set) f.set(*spl, std::any(MFFloat{0.0f, 1.0f}));
    if (f.x3dName == "keyValue" && f.set)
      f.set(*spl, std::any(MFVec3f{SFVec3f{0, 0, 0}, SFVec3f{8, 0, 0}}));
  }
  Scene scene;
  scene.addRootNode(sca);
  scene.addRootNode(spl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachInterpolators(scene, ctx); // production wiring — no manual attach

  ctx.postEvent(sca.get(), "set_fraction", std::any(SFFloat{0.25f}));
  ctx.postEvent(spl.get(), "set_fraction", std::any(SFFloat{1.0f}));
  ctx.process();

  float scaOut = 0.0f;
  for (auto &f : sca->fields())
    if (f.x3dName == "value_changed" && f.get) scaOut = std::any_cast<SFFloat>(f.get(*sca));
  CHECK_MESSAGE((feq(scaOut, 25.0f)), ("PIV-1 attachInterpolators wires ScalarInterpolator (->25)"));

  SFVec3f splOut{};
  for (auto &f : spl->fields())
    if (f.x3dName == "value_changed" && f.get) splOut = std::any_cast<SFVec3f>(f.get(*spl));
  CHECK_MESSAGE((feq(splOut.x, 8.0f)), ("PIV-1 attachInterpolators wires SplinePositionInterpolator (->x=8)"));
}

TEST_CASE("interpolator conformance: nurbs interpolators") {
  auto cp=std::make_shared<Coordinate>(); cp->setPoint({{1,0,0},{0.7071068f,0.7071068f,0},{0,1,0}});
  auto pos=std::make_shared<NurbsPositionInterpolator>(); pos->setControlPoint(cp); pos->setOrder(3); pos->setWeight({1.0,0.7071067811865476,1.0});
  auto ori=std::make_shared<NurbsOrientationInterpolator>(); ori->setControlPoint(cp); ori->setOrder(3); ori->setWeight({1.0,0.7071067811865476,1.0});
  X3DExecutionContext ctx; NurbsPositionInterpolatorSystem ps; NurbsOrientationInterpolatorSystem os; ps.attach(pos.get(),ctx); os.attach(ori.get(),ctx);
  post(ctx,pos.get(),0.5f); post(ctx,ori.get(),0.5f);
  auto p=pos->getValue_changed(); auto r=ori->getValue_changed();
  CHECK_MESSAGE((feq(p.x,0.7071068f)&&feq(p.y,0.7071068f)), ("NURBS rational quarter circle midpoint on unit circle"));
  CHECK_MESSAGE((feq(r.x,-0.7071f)&&feq(r.y,-0.7071f)&&feq(r.z,0)&&feq(r.angle,1.5708f)), ("NURBS tangent orientation follows quarter-circle tangent"));
  { // The same quarter circle 2000 units out: the tangent must not dissolve into float noise.
    auto far=std::make_shared<Coordinate>(); far->setPoint({{3000,2000,0},{2000+0.7071068f*1000,2000+0.7071068f*1000,0},{2000,3000,0}});
    auto ofar=std::make_shared<NurbsOrientationInterpolator>(); ofar->setControlPoint(far); ofar->setOrder(3); ofar->setWeight({1.0,0.7071067811865476,1.0});
    X3DExecutionContext fc; NurbsOrientationInterpolatorSystem fs; fs.attach(ofar.get(),fc); post(fc,ofar.get(),0.5f);
    auto rf=ofar->getValue_changed();
    CHECK_MESSAGE((std::fabs(rf.x+0.7071f)<1e-3f&&std::fabs(rf.y+0.7071f)<1e-3f&&std::fabs(rf.angle-1.5708f)<1e-3f), ("NURBS tangent stays accurate at large coordinates"));
  }
  { // §27.4.5: the tangent itself, not a difference quotient. At the start of a
    // quadratic Bezier arc it is exactly P1 - P0, +X: a quarter turn about +Y.
    auto arc=std::make_shared<Coordinate>(); arc->setPoint({{0,0,0},{1,0,0},{1,1,0}});
    auto oarc=std::make_shared<NurbsOrientationInterpolator>(); oarc->setControlPoint(arc); oarc->setOrder(3); oarc->setKnot({0,0,0,1,1,1});
    X3DExecutionContext ac; NurbsOrientationInterpolatorSystem as; as.attach(oarc.get(),ac); post(ac,oarc.get(),-0.5f);
    auto ra=oarc->getValue_changed();
    CHECK_MESSAGE((std::fabs(ra.x)<1e-6f&&std::fabs(ra.y-1)<1e-6f&&std::fabs(ra.z)<1e-6f&&std::fabs(ra.angle-1.5707963f)<1e-6f), ("NURBS tangent at the domain start is exact"));
  }
  auto line=std::make_shared<Coordinate>(); line->setPoint({{0,0,0},{2,4,6}});
  auto linear=std::make_shared<NurbsPositionInterpolator>(); linear->setControlPoint(line); linear->setOrder(2);
  X3DExecutionContext lc; ps.attach(linear.get(),lc); post(lc,linear.get(),0.25f);
  CHECK_MESSAGE((feq(linear->getValue_changed().x,.5f)&&feq(linear->getValue_changed().y,1)&&feq(linear->getValue_changed().z,1.5f)), ("degree-1 NURBS position is linear"));
  { // §27.4.7: set_fraction is the knot parameter. Knots -2 0 2 4 6 give domain [0,4].
    auto bent=std::make_shared<Coordinate>(); bent->setPoint({{0,0,0},{8,0,0},{8,8,0}});
    auto raw=std::make_shared<NurbsPositionInterpolator>(); raw->setControlPoint(bent); raw->setOrder(2); raw->setKnot({-2,0,2,4,6});
    X3DExecutionContext rc; ps.attach(raw.get(),rc);
    post(rc,raw.get(),0.5f); CHECK_MESSAGE((feq(raw->getValue_changed().x,2)&&feq(raw->getValue_changed().y,0)), ("NURBS fraction 0.5 is a quarter of the first span"));
    post(rc,raw.get(),3.0f); CHECK_MESSAGE((feq(raw->getValue_changed().x,8)&&feq(raw->getValue_changed().y,4)), ("NURBS fraction above one is a knot parameter"));
    post(rc,raw.get(),-1.0f); CHECK_MESSAGE((feq(raw->getValue_changed().x,0)), ("NURBS parameter clamps to the domain start"));
  }
  auto patchcp=std::make_shared<Coordinate>(); patchcp->setPoint({{0,0,0},{1,0,0},{0,1,0},{1,1,0}});
  auto surface=std::make_shared<NurbsSurfaceInterpolator>(); surface->setControlPoint(patchcp); surface->setUDimensionUnchecked(2); surface->setVDimensionUnchecked(2); surface->setUOrderUnchecked(2); surface->setVOrderUnchecked(2);
  X3DExecutionContext sc; NurbsSurfaceInterpolatorSystem ss; ss.attach(surface.get(),sc); sc.postEvent(surface.get(),"set_fraction",std::any(SFVec2f{.25f,.75f})); sc.process();
  auto sp=surface->getPosition_changed(); auto sn=surface->getNormal_changed();
  CHECK_MESSAGE((feq(sp.x,.25f)&&feq(sp.y,.75f)&&feq(sp.z,0)&&feq(sn.z,1)), ("bilinear NURBS surface point and normal"));
  { // §27.4.9: where the v = 1 row collapses to one point the normal is
    // undefined, but the point is not: position_changed is still sent.
    auto apex=std::make_shared<Coordinate>(); apex->setPoint({{0,0,0},{1,0,0},{0,1,0},{0,1,0}});
    auto tip=std::make_shared<NurbsSurfaceInterpolator>(); tip->setControlPoint(apex); tip->setUDimensionUnchecked(2); tip->setVDimensionUnchecked(2); tip->setUOrderUnchecked(2); tip->setVOrderUnchecked(2);
    tip->emitNormal_changed({7,7,7});
    X3DExecutionContext tc; NurbsSurfaceInterpolatorSystem ts; ts.attach(tip.get(),tc); tc.postEvent(tip.get(),"set_fraction",std::any(SFVec2f{.5f,1.f})); tc.process();
    auto tp=tip->getPosition_changed();
    CHECK_MESSAGE((feq(tp.x,0)&&feq(tp.y,1)&&feq(tp.z,0)), ("NURBS surface point at a collapsed edge is sent"));
    CHECK_MESSAGE((feq(tip->getNormal_changed().x,7)), ("NURBS surface sends no normal where it is undefined"));
  }
  auto bad=std::make_shared<NurbsPositionInterpolator>(); bad->setControlPoint(std::make_shared<Coordinate>()); bad->setOrder(3); bad->emitValue_changed({9,9,9});
  X3DExecutionContext bc; ps.attach(bad.get(),bc); post(bc,bad.get(),.5f);
  CHECK_MESSAGE((feq(bad->getValue_changed().x,9)), ("degenerate NURBS emits no NaN or value event"));
}

} // namespace


TEST_CASE("interpolator_initial_value_readback") {
  ScalarInterpolator scalar;
  scalar.setKeyValue(MFFloat{4.0f, 8.0f});
  X3DExecutionContext ctx;
  InterpolatorSystem<ScalarInterpolator, float> scalarSystem(
      [](const float &a, const float &b, float t) { return lerpf(a, b, t); });
  scalarSystem.attach(&scalar, ctx);
  INFO("ScalarInterpolator initial value_changed = " << scalar.getValue_changed());
  CHECK(feq(scalar.getValue_changed(), 4.0f));

  CoordinateInterpolator coord;
  coord.setKey(MFFloat{0.0f, 1.0f});
  coord.setKeyValue(MFVec3f{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}, {10, 11, 12}});
  MultiInterpolatorSystem<CoordinateInterpolator, SFVec3f> coordSystem(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); });
  coordSystem.attach(&coord, ctx);
  INFO("CoordinateInterpolator initial value_changed size = " << coord.getValue_changed().size());
  CHECK(coord.getValue_changed().size() == 2);
  if (coord.getValue_changed().size() == 2)
    CHECK(feq(coord.getValue_changed()[0].x, 1.0f));

  SplineScalarInterpolator spline;
  spline.setKeyValue(MFFloat{5.0f, 9.0f});
  SplineInterpolatorSystem<SplineScalarInterpolator, float> splineSystem;
  splineSystem.attach(&spline, ctx);
  CHECK(feq(spline.getValue_changed(), 5.0f));
}

TEST_CASE("interpolators with an empty keyValue read back the field type default") {
  X3DExecutionContext ctx;
  ScalarInterpolator scalar;
  InterpolatorSystem<ScalarInterpolator, float> scalarSystem(
      [](const float &a, const float &b, float t) { return lerpf(a, b, t); });
  scalarSystem.attach(&scalar, ctx);
  CHECK(feq(scalar.getValue_changed(), 0.0f));

  PositionInterpolator position;
  InterpolatorSystem<PositionInterpolator, SFVec3f> positionSystem(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); });
  positionSystem.attach(&position, ctx);
  CHECK((position.getValue_changed() == SFVec3f{0, 0, 0}));

  // Table 5.1: the SFRotation default is 0 0 1 0, not a zero axis.
  OrientationInterpolator orientation;
  InterpolatorSystem<OrientationInterpolator, SFRotation> orientationSystem(
      [](const SFRotation &a, const SFRotation &b, float t) { return slerpRotation(a, b, t); });
  orientationSystem.attach(&orientation, ctx);
  CHECK((orientation.getValue_changed() == SFRotation{0, 0, 1, 0}));
}

TEST_CASE("Interchange capacity: 1000 keys with 15000 coordinates per key") {
  CoordinateInterpolator coord;
  MFFloat keys(1000);
  MFVec3f values(1000 * 15000);
  for (std::size_t k = 0; k < keys.size(); ++k) {
    keys[k] = float(k) / 999;
    for (std::size_t j = 0; j < 15000; ++j)
      values[k * 15000 + j] = SFVec3f{keys[k], float(j), 0};
  }
  coord.setKey(std::move(keys));
  coord.setKeyValue(std::move(values));
  X3DExecutionContext ctx;
  MultiInterpolatorSystem<CoordinateInterpolator, SFVec3f> system(
      [](const SFVec3f &a, const SFVec3f &b, float t) {
        return lerpVec3(a, b, t);
      });
  system.attach(&coord, ctx);
  post(ctx, &coord, 0.5f);
  const auto output = coord.getValue_changed();
  REQUIRE(output.size() == 15000);
  CHECK(feq(output.front().x, 0.5f));
  CHECK(feq(output.back().x, 0.5f));
  CHECK(feq(output.back().y, 14999));
}

TEST_CASE("interpolator conformance: spline closed is ignored per 19.2.3") {
  using x3d::runtime::hermiteSpline;
  const MFFloat key{0.0f, 1.0f};
  const std::vector<float> values{0.0f, 8.0f};
  // End velocities given: closed changes nothing (open Hermite midpoint 3.5).
  const std::vector<float> velocity{2.0f, 6.0f};
  CHECK(hermiteSpline<float>(key, values, velocity, true, false, 0.5f) ==
        doctest::Approx(hermiteSpline<float>(key, values, velocity, false, false, 0.5f)));
  CHECK(hermiteSpline<float>(key, values, velocity, true, false, 0.5f) == doctest::Approx(3.5f));
  // End values differ: closed is ignored without velocities too.
  const MFFloat key3{0.0f, 0.5f, 1.0f};
  const std::vector<float> values3{0.0f, 4.0f, 1.0f};
  CHECK(hermiteSpline<float>(key3, values3, {}, true, false, 0.25f) ==
        doctest::Approx(hermiteSpline<float>(key3, values3, {}, false, false, 0.25f)));
}

TEST_CASE("interpolator conformance: a closed spline wraps key times by the loop period") {
  using x3d::runtime::hermiteSpline;
  // Closed loop with uneven keys. §19.2.4 scales the seam tangents by
  // d = (t_1 - t_0) + (t_{N-1} - t_{N-2}) = 0.7: T0_0 = T_0 * 2 * 0.6 / 0.7 with
  // T_0 = (v_1 - v_{N-2}) / 2 = 1, and T1_1 = T_1 * F-_1 = -0.5 * 1.5.
  const MFFloat key{0.0f, 0.1f, 0.4f, 1.0f};
  const std::vector<float> values{0.0f, 1.0f, -1.0f, 0.0f};
  const float t00 = 1.0f * 2.0f * 0.6f / 0.7f, t11 = -0.5f * 1.5f;
  const float expected = 0.5f * 0.0f + 0.5f * 1.0f + 0.125f * t00 - 0.125f * t11;
  CHECK(hermiteSpline<float>(key, values, {}, true, false, 0.05f) ==
        doctest::Approx(expected).epsilon(1e-4));
}

TEST_CASE("linear interpolators send exactly keyValue[i] at key[i]") {
  X3DExecutionContext ctx;
  ScalarInterpolator scalar;
  scalar.setKey({0, 0.5f, 1});
  scalar.setKeyValue({1e8f, 1, 0});
  InterpolatorSystem<ScalarInterpolator, float> scalars(lerpf);
  scalars.attach(&scalar, ctx);
  post(ctx, &scalar, 0.5f);
  CHECK(scalar.getValue_changed() == 1.0f);

  OrientationInterpolator turn;
  turn.setKey({0, 0.5f, 1});
  turn.setKeyValue({{0, 1, 0, 0}, {0, 1, 0, 4}, {0, 1, 0, 6}});
  InterpolatorSystem<OrientationInterpolator, SFRotation> rotations(slerpRotation);
  rotations.attach(&turn, ctx);
  post(ctx, &turn, 0.5f);
  CHECK((turn.getValue_changed() == SFRotation{0, 1, 0, 4}));

  CoordinateInterpolator points;
  points.setKey({0, 0.5f, 1});
  points.setKeyValue({{1e8f, 0, 0}, {1, 0, 0}, {0, 0, 0}});
  MultiInterpolatorSystem<CoordinateInterpolator, SFVec3f> rows(lerpVec3);
  rows.attach(&points, ctx);
  post(ctx, &points, 0.5f);
  CHECK((points.getValue_changed() == MFVec3f{{1, 0, 0}}));
}

TEST_CASE("interpolators with too few keyValues never send a made-up value") {
  X3DExecutionContext ctx;
  int events = 0;
  ctx.addFieldWriteListener([&](const FieldAddress &a) { events += a.field == "value_changed"; });

  PositionInterpolator none;
  none.setKey({0, 1});
  InterpolatorSystem<PositionInterpolator, SFVec3f> positions(lerpVec3);
  positions.attach(&none, ctx);
  post(ctx, &none, 0.5f);
  CoordinateInterpolator shortRow;
  shortRow.setKey({0, 0.5f, 1});
  shortRow.setKeyValue({{1, 1, 1}});
  MultiInterpolatorSystem<CoordinateInterpolator, SFVec3f> rows(lerpVec3);
  rows.attach(&shortRow, ctx);
  post(ctx, &shortRow, 0.5f);
  CHECK(events == 0);

  // The values that exist are used, and the last one holds.
  SplineScalarInterpolator spline;
  spline.setKey({0, 0.5f, 1});
  spline.setKeyValue({4, 6});
  SplineInterpolatorSystem<SplineScalarInterpolator, float> splines;
  splines.attach(&spline, ctx);
  post(ctx, &spline, 0.25f);
  CHECK(feq(spline.getValue_changed(), 5.0f));
  post(ctx, &spline, 0.9f);
  CHECK(spline.getValue_changed() == 6.0f);
  SquadOrientationInterpolator squad;
  squad.setKey({0, 0.5f, 1});
  squad.setKeyValue({{0, 1, 0, 1}, {0, 1, 0, 2}});
  SquadOrientationInterpolatorSystem squads;
  squads.attach(&squad, ctx);
  post(ctx, &squad, 0.9f);
  CHECK((squad.getValue_changed() == SFRotation{0, 1, 0, 2}));
}
