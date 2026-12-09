// hanim_ik_test.cpp — solveJointChainIK and §26.3.3 HAnimJoint.stiffness.
#include "HAnimIK.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::hanim;
using x3d::test::setF;

namespace {
// A two-bone arm along +X: shoulder at the origin, elbow at x=1, hand at x=2.
struct Arm {
  std::shared_ptr<X3DNode> shoulder = createX3DNode("HAnimJoint");
  std::shared_ptr<X3DNode> elbow = createX3DNode("HAnimJoint");
  Arm() {
    setF(elbow, "center", std::any(SFVec3f{1, 0, 0}));
  }
  std::vector<const X3DNode *> chain() const { return {shoulder.get(), elbow.get()}; }
};

SFVec3f reach(const Arm &arm, const std::vector<IkJointRotation> &r) {
  // Mirror the joints' frames with the solved rotations.
  const Mat4 shoulder = Mat4::rotation(r[0].rotation);
  const Mat4 elbow = Mat4::translation({1, 0, 0}) * Mat4::rotation(r[1].rotation) *
                     Mat4::translation({-1, 0, 0});
  (void)arm;
  return (shoulder * elbow).transformPoint({2, 0, 0});
}

float distance(const SFVec3f &a, const SFVec3f &b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
} // namespace

TEST_CASE("IK: a free chain reaches a target inside its span") {
  Arm arm;
  const SFVec3f target{1.0f, 1.2f, 0.0f};
  auto solved = solveJointChainIK(arm.chain(), {2, 0, 0}, Mat4::identity(), target, {64, 1e-5f});
  REQUIRE(solved.size() == 2);
  CHECK(solved[0].joint == arm.shoulder.get());
  CHECK(distance(reach(arm, solved), target) < 1e-3f);
}

TEST_CASE("IK: stiffness 1 locks an axis, stiffness 0 leaves it free") {
  Arm arm;
  // Reaching up (+Y) from +X turns about Z. A fully stiff Z on both joints
  // leaves the arm where it is.
  setF(arm.shoulder, "stiffness", std::any(MFFloat{0, 0, 1}));
  setF(arm.elbow, "stiffness", std::any(MFFloat{0, 0, 1}));
  const SFVec3f target{0.0f, 2.0f, 0.0f};
  auto stiff = solveJointChainIK(arm.chain(), {2, 0, 0}, Mat4::identity(), target);
  CHECK(distance(reach(arm, stiff), {2, 0, 0}) < 1e-4f);

  // Half stiffness converges more slowly than none over one sweep.
  setF(arm.shoulder, "stiffness", std::any(MFFloat{0, 0, 0.5f}));
  setF(arm.elbow, "stiffness", std::any(MFFloat{0, 0, 0.5f}));
  auto half = solveJointChainIK(arm.chain(), {2, 0, 0}, Mat4::identity(), target, {1, 0});
  setF(arm.shoulder, "stiffness", std::any(MFFloat{0, 0, 0}));
  setF(arm.elbow, "stiffness", std::any(MFFloat{0, 0, 0}));
  auto free = solveJointChainIK(arm.chain(), {2, 0, 0}, Mat4::identity(), target, {1, 0});
  CHECK(distance(reach(arm, free), target) < distance(reach(arm, half), target));
  setF(arm.shoulder, "stiffness", std::any(MFFloat{}));
  setF(arm.elbow, "stiffness", std::any(MFFloat{}));
  const auto empty = solveJointChainIK(arm.chain(), {2, 0, 0}, Mat4::identity(), target, {1, 0});
  REQUIRE(empty.size() == free.size());
  for (std::size_t i = 0; i < free.size(); ++i)
    CHECK(empty[i].rotation == free[i].rotation);
}

TEST_CASE("IK: limits clamp the solved rotation, and non-joints pass through") {
  Arm arm;
  setF(arm.shoulder, "llimit", std::any(MFFloat{0, 0, -0.1f}));
  setF(arm.shoulder, "ulimit", std::any(MFFloat{0, 0, 0.1f}));
  setF(arm.elbow, "llimit", std::any(MFFloat{0, 0, -0.1f}));
  setF(arm.elbow, "ulimit", std::any(MFFloat{0, 0, 0.1f}));
  auto solved = solveJointChainIK(arm.chain(), {2, 0, 0}, Mat4::identity(), {0, 2, 0});
  for (const auto &r : solved) CHECK(std::fabs(r.rotation.angle) <= 0.1f + 1e-4f);

  auto group = createX3DNode("Group");
  auto mixed = solveJointChainIK({group.get()}, {0, 0, 0}, Mat4::identity(), {1, 1, 1});
  REQUIRE(mixed.size() == 1);
  CHECK(mixed[0].rotation.angle == 0.0f);
}
