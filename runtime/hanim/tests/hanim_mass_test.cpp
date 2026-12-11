// hanim_mass_test.cpp — §26.3.4 HAnimSegment mass, centerOfMass, momentsOfInertia.
#include "HAnimMass.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <memory>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::hanim;
using x3d::test::setF;

namespace {
std::shared_ptr<X3DNode> segment(float mass, SFVec3f com, const MFFloat &moments = {}) {
  auto s = createX3DNode("HAnimSegment");
  setF(s, "mass", std::any(SFFloat{mass}));
  setF(s, "centerOfMass", std::any(com));
  if (!moments.empty()) setF(s, "momentsOfInertia", std::any(moments));
  return s;
}
} // namespace

TEST_CASE("mass properties: total, centre and parallel-axis inertia") {
  const MFFloat unit{1, 0, 0, 0, 1, 0, 0, 0, 1};
  auto a = segment(1, {0, 0, 0}, unit);
  auto b = segment(3, {0, 0, 0}, unit);
  auto none = segment(0, {9, 9, 9}); // no mass: skipped
  const auto props = massProperties({{a.get(), Mat4::identity()},
                                     {b.get(), Mat4::translation({4, 0, 0})},
                                     {none.get(), Mat4::identity()}});
  CHECK(props.segments == 2);
  CHECK(props.mass == doctest::Approx(4));
  CHECK(props.centerOfMass.x == doctest::Approx(3));
  // About x: no offset. About y and z: 1*3^2 + 3*1^2 = 12, plus 2 own.
  CHECK(props.inertia[0] == doctest::Approx(2));
  CHECK(props.inertia[4] == doctest::Approx(14));
  CHECK(props.inertia[8] == doctest::Approx(14));
  CHECK(props.inertia[1] == doctest::Approx(0));
}

TEST_CASE("mass properties: a rotated segment's tensor turns into world axes") {
  auto s = segment(2, {0, 0, 0}, MFFloat{5, 0, 0, 0, 1, 0, 0, 0, 1});
  const auto props =
      massProperties({{s.get(), Mat4::rotation({0, 0, 1, 1.57079633f})}}); // x -> y
  CHECK(props.inertia[0] == doctest::Approx(1).epsilon(1e-4));
  CHECK(props.inertia[4] == doctest::Approx(5).epsilon(1e-4));
}

TEST_CASE("mass properties: a humanoid's segments placed by their joints") {
  auto seg = segment(10, {0, 1, 0});
  auto joint = createX3DNode("HAnimJoint");
  setF(joint, "translation", std::any(SFVec3f{2, 0, 0}));
  setF(joint, "children", std::any(MFNode{seg}));
  auto humanoid = createX3DNode("HAnimHumanoid");
  setF(humanoid, "skeleton", std::any(MFNode{joint}));
  setF(humanoid, "joints", std::any(MFNode{joint}));
  setF(humanoid, "segments", std::any(MFNode{seg}));
  Scene scene;
  scene.addRootNode(humanoid);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0);
  const auto props = humanoidMassProperties(ctx, *humanoid);
  CHECK(props.mass == doctest::Approx(10));
  CHECK(props.centerOfMass.x == doctest::Approx(2));
  CHECK(props.centerOfMass.y == doctest::Approx(1));
}
