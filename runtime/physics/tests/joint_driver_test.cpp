// §37 joints through PhysicsSystem with a scripted backend (no engine): the
// constraint each joint asks for, run-time field changes, the forces the
// system applies itself (sliderForce, MotorJoint torques) and the output fields
// computed from body poses the test sets.
#include "doctest/doctest.h"
#include "PhysicsSystem.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/BallJoint.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/DoubleAxisHingeJoint.hpp"
#include "x3d/nodes/MotorJoint.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/SingleAxisHingeJoint.hpp"
#include "x3d/nodes/SliderJoint.hpp"
#include "x3d/nodes/UniversalJoint.hpp"

#include <cmath>
#include <map>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {

struct BodyState {
  SFVec3f pos{0, 0, 0};
  SFRotation ori{0, 0, 1, 0};
  SFVec3f lin{0, 0, 0}, ang{0, 0, 0};
};

class ScriptedBackend : public PhysicsBackend {
public:
  std::map<BodyHandle, BodyState> bodies;
  std::vector<ConstraintDesc> added;
  std::vector<std::pair<ConstraintHandle, ConstraintDesc>> updated, replaced;
  std::map<BodyHandle, std::pair<SFVec3f, SFVec3f>> lastForce; // force, torque
  bool allowUpdate = true;

  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &, bool,
                     const SFVec3f &pos, const SFRotation &ori, const SFVec3f &,
                     const SFVec3f &) override {
    const BodyHandle h = static_cast<BodyHandle>(bodies.size() + 1);
    bodies[h] = BodyState{pos, ori, {0, 0, 0}, {0, 0, 0}};
    return h;
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &d) override {
    added.push_back(d);
    return static_cast<ConstraintHandle>(added.size());
  }
  bool updateConstraint(WorldHandle, ConstraintHandle c, const ConstraintDesc &d) override {
    if (!allowUpdate) return false;
    updated.emplace_back(c, d);
    return true;
  }
  bool replaceConstraint(WorldHandle, ConstraintHandle c, const ConstraintDesc &d) override {
    replaced.emplace_back(c, d);
    return true;
  }
  void applyForce(WorldHandle, BodyHandle b, const SFVec3f &f, const SFVec3f &t) override {
    lastForce[b] = {f, t};
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void getBodyVelocity(WorldHandle, BodyHandle b, SFVec3f &lin, SFVec3f &ang) const override {
    lin = bodies.at(b).lin;
    ang = bodies.at(b).ang;
  }
  void step(WorldHandle, double) override {}
  void getBodyTransform(WorldHandle, BodyHandle b, SFVec3f &pos,
                        SFRotation &ori) const override {
    pos = bodies.at(b).pos;
    ori = bodies.at(b).ori;
  }
};

std::shared_ptr<RigidBody> makeBody(SFVec3f pos) {
  auto box = std::make_shared<Box>();
  auto shape = std::make_shared<Shape>();
  shape->setGeometry(box);
  auto collidable = std::make_shared<CollidableShape>();
  collidable->setShapeUnchecked(shape);
  auto body = std::make_shared<RigidBody>();
  body->setMass(1.0f);
  body->setPosition(pos);
  body->setGeometry(MFNode{collidable});
  return body;
}

struct Rig {
  std::shared_ptr<ScriptedBackend> backend = std::make_shared<ScriptedBackend>();
  std::shared_ptr<RigidBody> b1 = makeBody({0, 0, 0});
  std::shared_ptr<RigidBody> b2 = makeBody({0, 2, 0});
  std::shared_ptr<RigidBodyCollection> collection = std::make_shared<RigidBodyCollection>();
  X3DExecutionContext ctx;
  std::shared_ptr<PhysicsSystem> physics = std::make_shared<PhysicsSystem>(backend);
  double t = 0.0;

  void attach(MFNode joints) {
    collection->setBodies(MFNode{b1, b2});
    collection->setJoints(std::move(joints));
    physics->attach(collection.get(), ctx);
    ctx.addSystem(physics);
    ctx.tick(t); // establish the clock
  }
  void step() {
    t += 1.0 / 60.0 + 1e-9;
    ctx.tick(t);
  }
  BodyState &s1() { return backend->bodies[1]; }
  BodyState &s2() { return backend->bodies[2]; }
};

bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }
bool near(const SFVec3f &a, const SFVec3f &b, float eps = 1e-4f) {
  return near(a.x, b.x, eps) && near(a.y, b.y, eps) && near(a.z, b.z, eps);
}

} // namespace

TEST_CASE("each joint type asks the backend for its constraint") {
  Rig r;
  auto ball = std::make_shared<BallJoint>();
  ball->setAnchorPoint({0, 1, 0});
  auto uni = std::make_shared<UniversalJoint>();
  uni->setAxis1({1, 0, 0});
  uni->setAxis2({0, 0, 1});
  auto dah = std::make_shared<DoubleAxisHingeJoint>();
  dah->setAxis1({0, 1, 0});
  dah->setAxis2({1, 0, 0});
  dah->setMinAngle1(-0.5f);
  dah->setMaxAngle1(0.5f);
  dah->setDesiredAngularVelocity2(3.0f);
  dah->setMaxTorque2(10.0f);
  dah->setSuspensionForce(200.0f);
  auto motor = std::make_shared<MotorJoint>();
  for (const auto &j : std::vector<std::shared_ptr<X3DRigidJointNode>>{ball, uni, dah, motor}) {
    j->setBody1(r.b1);
    j->setBody2(r.b2);
  }
  r.attach(MFNode{ball, uni, dah, motor});

  REQUIRE(r.backend->added.size() == 3); // MotorJoint applies torques itself
  CHECK(r.physics->jointCount() == 4);
  CHECK(r.backend->added[0].kind == ConstraintDesc::Kind::Ball);
  CHECK(near(r.backend->added[0].anchor, {0, 1, 0}));
  const ConstraintDesc &u = r.backend->added[1];
  CHECK(u.kind == ConstraintDesc::Kind::Universal);
  CHECK(near(u.axis, {1, 0, 0}));
  CHECK(near(u.axis2, {0, 0, 1}));
  const ConstraintDesc &d = r.backend->added[2];
  CHECK(d.kind == ConstraintDesc::Kind::DoubleAxisHinge);
  CHECK(d.bodyA == 1);
  CHECK(d.bodyB == 2);
  CHECK(near(d.minLimit, -0.5f));
  CHECK(near(d.maxLimit, 0.5f));
  CHECK(near(d.motor2Velocity, 3.0f));
  CHECK(near(d.motor2MaxTorque, 10.0f));
  CHECK(near(d.suspensionForce, 200.0f));
}

TEST_CASE("a joint with only body2 binds body2 to the world with flipped limits") {
  Rig r;
  auto hinge = std::make_shared<SingleAxisHingeJoint>();
  hinge->setBody2(r.b2);
  hinge->setAxis({0, 0, 1});
  hinge->setMinAngle(-0.2f);
  hinge->setMaxAngle(0.7f);
  r.attach(MFNode{hinge});
  REQUIRE(r.backend->added.size() == 1);
  CHECK(r.backend->added[0].bodyA == 2);
  CHECK(r.backend->added[0].bodyB == kInvalidBodyHandle);
  CHECK(near(r.backend->added[0].minLimit, -0.7f));
  CHECK(near(r.backend->added[0].maxLimit, 0.2f));
}

TEST_CASE("run-time joint field changes update or rebuild the constraint") {
  Rig r;
  auto hinge = std::make_shared<SingleAxisHingeJoint>();
  hinge->setBody1(r.b1);
  hinge->setBody2(r.b2);
  hinge->setAxis({0, 0, 1});
  hinge->setAnchorPoint({0, 1, 0});
  r.attach(MFNode{hinge});
  r.step();
  CHECK(r.backend->updated.empty());
  CHECK(r.backend->replaced.empty());

  SUBCASE("a limit change updates in place") {
    hinge->setMaxAngle(0.3f);
    hinge->setStopBounce(0.5f);
    r.step();
    REQUIRE(r.backend->updated.size() == 1);
    CHECK(r.backend->updated[0].first == 1);
    CHECK(near(r.backend->updated[0].second.maxLimit, 0.3f));
    CHECK(near(r.backend->updated[0].second.stopBounce, 0.5f));
    r.step();
    CHECK(r.backend->updated.size() == 1); // no further change
  }
  SUBCASE("an anchor change rebuilds from the current pose") {
    r.s1().pos = {0, 0.5f, 0};
    hinge->setAnchorPoint({0, 1.5f, 0});
    r.step();
    REQUIRE(r.backend->replaced.size() == 1);
    CHECK(near(r.backend->replaced[0].second.anchor, {0, 1.5f, 0}));
  }
  SUBCASE("a backend that cannot update rebuilds instead") {
    r.backend->allowUpdate = false;
    hinge->setMinAngle(-0.1f);
    r.step();
    CHECK(r.backend->replaced.size() == 1);
  }
}

TEST_CASE("sliderForce pushes the bodies apart along the axis") {
  Rig r;
  auto slider = std::make_shared<SliderJoint>();
  slider->setBody1(r.b1);
  slider->setBody2(r.b2);
  slider->setAxis({0, 1, 0});
  slider->setSliderForce(5.0f);
  r.attach(MFNode{slider});
  r.step();
  CHECK(near(r.backend->lastForce[1].first, {0, -5, 0}));
  CHECK(near(r.backend->lastForce[2].first, {0, 5, 0}));
  REQUIRE(r.backend->added.size() == 1);
  CHECK(near(r.backend->added[0].anchor, {0, 1, 0})); // both move: halfway
}

TEST_CASE("MotorJoint applies its enabled axis torques, equal and opposite") {
  Rig r;
  auto motor = std::make_shared<MotorJoint>();
  motor->setBody1(r.b1);
  motor->setBody2(r.b2);
  motor->setEnabledAxes(2);
  motor->setAxis1Torque(2.0f);
  motor->setAxis2Torque(3.0f);
  motor->setAxis3Torque(7.0f); // axis 3 not enabled
  r.attach(MFNode{motor});
  r.step();
  CHECK(near(r.backend->lastForce[1].second, {2, 3, 0}));
  CHECK(near(r.backend->lastForce[2].second, {-2, -3, 0}));
}

TEST_CASE("joint outputs follow forceOutput and the body poses") {
  Rig r;
  SUBCASE("NONE (the default) posts nothing") {
    auto hinge = std::make_shared<SingleAxisHingeJoint>();
    hinge->setBody1(r.b1);
    hinge->setBody2(r.b2);
    hinge->setAxis({0, 0, 1});
    r.attach(MFNode{hinge});
    r.s1().ori = {0, 0, 1, 0.5f};
    r.step();
    CHECK(hinge->getAngle() == 0.0f);
  }
  SUBCASE("SingleAxisHingeJoint angle, rate and anchors") {
    auto hinge = std::make_shared<SingleAxisHingeJoint>();
    hinge->setBody1(r.b1);
    hinge->setBody2(r.b2);
    hinge->setAxis({0, 0, 1});
    hinge->setAnchorPoint({0, 1, 0});
    hinge->setForceOutput(MFString{"ALL"});
    r.attach(MFNode{hinge});
    r.s1().ori = {0, 0, 1, 0.5f};
    r.s1().ang = {0, 0, 2.0f};
    r.s2().pos = {0, 3, 0};
    r.step();
    CHECK(near(hinge->getAngle(), 0.5f));
    CHECK(near(hinge->getAngleRate(), 2.0f));
    // The anchor rides each body and is reported in that body's initial
    // frame: body1 rotated it about its origin; body2 started at (0,2,0) and
    // carried the anchor from (0,1,0) to (0,2,0), its initial origin.
    const float s = std::sin(0.5f), c = std::cos(0.5f);
    CHECK(near(hinge->getBody1AnchorPoint(), {-s, c, 0}));
    CHECK(near(hinge->getBody2AnchorPoint(), {0, 0, 0}));
  }
  SUBCASE("only the listed fields are posted") {
    auto hinge = std::make_shared<SingleAxisHingeJoint>();
    hinge->setBody1(r.b1);
    hinge->setBody2(r.b2);
    hinge->setAxis({0, 0, 1});
    hinge->setForceOutput(MFString{"angleRate"});
    r.attach(MFNode{hinge});
    r.s1().ori = {0, 0, 1, 0.5f};
    r.s1().ang = {0, 0, 2.0f};
    r.step();
    CHECK(hinge->getAngle() == 0.0f);
    CHECK(near(hinge->getAngleRate(), 2.0f));
  }
  SUBCASE("NONE suppresses the other listed fields") {
    auto hinge = std::make_shared<SingleAxisHingeJoint>();
    hinge->setBody1(r.b1);
    hinge->setBody2(r.b2);
    hinge->setAxis({0, 0, 1});
    hinge->setForceOutput(MFString{"NONE", "angleRate"});
    r.attach(MFNode{hinge});
    r.s1().ori = {0, 0, 1, 0.5f};
    r.s1().ang = {0, 0, 2.0f};
    r.step();
    CHECK(hinge->getAngleRate() == 0.0f);
  }
  SUBCASE("SliderJoint separation and rate") {
    auto slider = std::make_shared<SliderJoint>();
    slider->setBody1(r.b1);
    slider->setBody2(r.b2);
    slider->setAxis({0, 1, 0});
    slider->setForceOutput(MFString{"ALL"});
    r.attach(MFNode{slider});
    r.s2().pos = {0.3f, 2.25f, 0};
    r.s2().lin = {0, 1.5f, 0};
    r.step();
    CHECK(near(slider->getSeparation(), 0.25f));
    CHECK(near(slider->getSeparationRate(), 1.5f));
  }
  SUBCASE("DoubleAxisHingeJoint hinge angles and axes") {
    auto dah = std::make_shared<DoubleAxisHingeJoint>();
    dah->setBody1(r.b1);
    dah->setBody2(r.b2);
    dah->setAxis1({0, 1, 0}); // steering, on body1
    dah->setAxis2({1, 0, 0}); // axle, on body2
    dah->setForceOutput(MFString{"ALL"});
    r.attach(MFNode{dah});
    // Body2 (the wheel) spins -0.8 about the axle: body1 relative to it is +0.8.
    r.s2().ori = {1, 0, 0, -0.8f};
    r.s2().ang = {-4.0f, 0, 0};
    // Body1 steers 0.3 about its axis.
    r.s1().ori = {0, 1, 0, 0.3f};
    r.s1().ang = {0, 1.0f, 0};
    r.step();
    CHECK(near(dah->getHinge2Angle(), 0.8f, 1e-3f));
    CHECK(near(dah->getHinge2AngleRate(), 4.0f));
    CHECK(near(dah->getHinge1Angle(), 0.3f, 1e-3f));
    CHECK(near(dah->getHinge1AngleRate(), 1.0f, 1e-3f));
    CHECK(near(dah->getBody1Axis(), {0, 1, 0}));
    CHECK(near(dah->getBody2Axis(), {1, 0, 0}));
  }
  SUBCASE("UniversalJoint axes ride their bodies") {
    auto uni = std::make_shared<UniversalJoint>();
    uni->setBody1(r.b1);
    uni->setBody2(r.b2);
    uni->setAxis1({1, 0, 0});
    uni->setAxis2({0, 0, 1});
    uni->setForceOutput(MFString{"body1Axis", "body2Axis"});
    r.attach(MFNode{uni});
    r.s1().ori = {0, 0, 1, 1.5707963f};
    r.s2().ori = {1, 0, 0, 1.5707963f};
    r.step();
    CHECK(near(uni->getBody1Axis(), {0, 1, 0}));
    CHECK(near(uni->getBody2Axis(), {0, -1, 0}));
  }
  SUBCASE("UniversalJoint axes are given in each body's initial frame") {
    r.b1->setOrientation({0, 0, 1, 1.5707963f}); // body1 starts a quarter turn about z
    auto uni = std::make_shared<UniversalJoint>();
    uni->setBody1(r.b1);
    uni->setBody2(r.b2);
    uni->setAxis1({0, 1, 0});
    uni->setAxis2({0, 0, 1});
    uni->setForceOutput(MFString{"body1Axis", "body2Axis"});
    r.attach(MFNode{uni});
    r.step();
    CHECK(near(uni->getBody1Axis(), {1, 0, 0})); // world y in body1's frame
    CHECK(near(uni->getBody2Axis(), {0, 0, 1}));
    r.s1().ori = {0, 0, 1, 3.1415927f}; // a further quarter turn
    r.step();
    CHECK(near(uni->getBody1Axis(), {0, 1, 0}));
  }
  SUBCASE("MotorJoint angles: computed with autoCalc, else the supplied ones") {
    auto motor = std::make_shared<MotorJoint>();
    motor->setBody1(r.b1);
    motor->setBody2(r.b2);
    motor->setEnabledAxes(2);
    motor->setAxis2Angle(0.9f);
    motor->setForceOutput(MFString{"ALL"});
    r.attach(MFNode{motor});
    r.s1().ori = {1, 0, 0, 0.4f};
    r.s1().ang = {0.5f, 0, 0};
    r.step();
    CHECK(motor->getMotor1Angle() == 0.0f); // the supplied axis1Angle
    CHECK(near(motor->getMotor2Angle(), 0.9f));
    CHECK(near(motor->getMotor1AngleRate(), 0.5f));
    motor->setAutoCalcUnchecked(true);
    r.s1().ori = {1, 0, 0, 0.45f};
    r.step();
    CHECK(near(motor->getMotor1Angle(), 0.45f));
    CHECK(near(motor->getMotor2Angle(), 0.0f));
    CHECK(motor->getMotor3Angle() == 0.0f); // axis 3 not enabled
  }
}

TEST_CASE("the collection's constantForceMix and errorCorrection reach every joint") {
  // §37.4.11: constantForceMix softens every constraint, joints and their
  // stops included; DoubleAxisHingeJoint keeps its own stop1ConstantForceMix.
  Rig r;
  r.collection->setConstantForceMix(0.25f);
  r.collection->setErrorCorrection(0.5f);
  auto hinge = std::make_shared<SingleAxisHingeJoint>();
  auto slider = std::make_shared<SliderJoint>();
  auto dah = std::make_shared<DoubleAxisHingeJoint>();
  dah->setStop1ConstantForceMix(0.003f);
  for (const auto &j : std::vector<std::shared_ptr<X3DRigidJointNode>>{hinge, slider, dah}) {
    j->setBody1(r.b1);
    j->setBody2(r.b2);
  }
  r.attach(MFNode{hinge, slider, dah});
  REQUIRE(r.backend->added.size() == 3);
  for (const ConstraintDesc &d : r.backend->added) {
    CHECK(d.constantForceMix == 0.25f);
    CHECK(d.errorCorrection == 0.5f);
  }
  CHECK(r.backend->added[0].stopConstantForceMix == 0.25f);
  CHECK(r.backend->added[1].stopConstantForceMix == 0.25f);
  CHECK(r.backend->added[2].stopConstantForceMix == 0.003f);

  // A run-time write updates the constraints in place, before the next step.
  r.collection->setConstantForceMix(0.0f);
  r.step();
  REQUIRE(r.backend->updated.size() == 3);
  CHECK(r.backend->replaced.empty());
  CHECK(r.backend->updated[0].second.constantForceMix == 0.0f);
  CHECK(r.backend->updated[0].second.stopConstantForceMix == 0.0f);
  CHECK(r.backend->updated[2].second.stopConstantForceMix == 0.003f);
}
