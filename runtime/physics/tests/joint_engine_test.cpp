// §37 compound joints on the Jolt backend through PhysicsSystem: UniversalJoint,
// DoubleAxisHingeJoint (limits, motors, suspension), MotorJoint torques,
// SliderJoint.sliderForce and stops, and the joints' output fields.
#include "doctest/doctest.h"
#include "JoltBackend.hpp"
#include "PhysicsSystem.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/DoubleAxisHingeJoint.hpp"
#include "x3d/nodes/MotorJoint.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/SingleAxisHingeJoint.hpp"
#include "x3d/nodes/SliderJoint.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/UniversalJoint.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {

std::shared_ptr<RigidBody> sphereBody(SFVec3f pos, float radius = 0.2f, float mass = 1.0f) {
  auto s = std::make_shared<Sphere>();
  s->setRadiusUnchecked(radius);
  auto shape = std::make_shared<Shape>();
  shape->setGeometry(s);
  auto c = std::make_shared<CollidableShape>();
  c->setShapeUnchecked(shape);
  auto b = std::make_shared<RigidBody>();
  b->setMass(mass);
  b->setPosition(pos);
  b->setGeometry(MFNode{c});
  return b;
}

std::shared_ptr<RigidBody> fixedBody(SFVec3f pos) {
  auto box = std::make_shared<Box>();
  box->setSizeUnchecked({0.2f, 0.2f, 0.2f});
  auto shape = std::make_shared<Shape>();
  shape->setGeometry(box);
  auto c = std::make_shared<CollidableShape>();
  c->setShapeUnchecked(shape);
  auto b = std::make_shared<RigidBody>();
  b->setFixed(true);
  b->setPosition(pos);
  b->setGeometry(MFNode{c});
  return b;
}

struct Sim {
  std::shared_ptr<RigidBodyCollection> world = std::make_shared<RigidBodyCollection>();
  X3DExecutionContext ctx;
  std::shared_ptr<PhysicsSystem> physics =
      std::make_shared<PhysicsSystem>(std::make_shared<JoltBackend>());
  double t = 0.0;

  Sim(MFNode bodies, MFNode joints, SFVec3f gravity) {
    world->setGravity(gravity);
    world->setBodies(std::move(bodies));
    world->setJoints(std::move(joints));
    physics->attach(world.get(), ctx);
    ctx.addSystem(physics);
    ctx.tick(t);
  }
  void run(int frames) {
    for (int i = 0; i < frames; ++i) {
      t += 1.0 / 60.0;
      ctx.tick(t);
    }
  }
};

float angleAbout(const SFRotation &r, SFVec3f axis) {
  // Signed rotation angle of r about a unit axis (r's own axis may differ).
  const float s = std::sin(r.angle * 0.5f);
  const float p = (r.x * axis.x + r.y * axis.y + r.z * axis.z) * s;
  return 2.0f * std::atan2(p, std::cos(r.angle * 0.5f));
}

} // namespace

TEST_CASE("UniversalJoint passes swing about both axes but blocks the twist") {
  auto twistOf = [](bool universal) {
    auto body = sphereBody({0, -1, 0});
    body->setTorques(MFVec3f{SFVec3f{0, 0.5f, 0}}); // about the cross axis
    std::shared_ptr<X3DRigidJointNode> joint;
    if (universal) {
      auto u = std::make_shared<UniversalJoint>();
      u->setAxis1({1, 0, 0});
      u->setAxis2({0, 0, 1});
      joint = u;
    } else {
      auto h = std::make_shared<SingleAxisHingeJoint>();
      h->setAxis({0, 1, 0});
      joint = h;
    }
    joint->setBody1(body);
    Sim sim(MFNode{body}, MFNode{joint}, {0, 0, 0});
    sim.run(60);
    return std::fabs(angleAbout(body->getOrientation(), {0, 1, 0}));
  };
  const float blocked = twistOf(true), free = twistOf(false);
  std::fprintf(stderr, "[universal] twist blocked=%f free=%f\n", blocked, free);
  CHECK(blocked < 0.02f);
  CHECK(free > 0.5f);

  // A swing about axis1 is free: the body swings about x under a push.
  auto body = sphereBody({0, -1, 0});
  body->setForces(MFVec3f{SFVec3f{0, 0, 2.0f}});
  auto u = std::make_shared<UniversalJoint>();
  u->setAxis1({1, 0, 0});
  u->setAxis2({0, 0, 1});
  u->setBody1(body);
  u->setForceOutput(MFString{"ALL"});
  Sim sim(MFNode{body}, MFNode{u}, {0, 0, 0});
  sim.run(30);
  const SFVec3f p = body->getPosition();
  CHECK(p.z > 0.1f);
  CHECK(std::fabs(std::sqrt(p.y * p.y + p.z * p.z) - 1.0f) < 0.03f); // anchor holds
  CHECK(std::fabs(u->getBody2AnchorPoint().y) < 1e-4f); // world anchor stays at 0
}

TEST_CASE("DoubleAxisHingeJoint motor spins the wheel at the desired rate") {
  auto base = fixedBody({0, 1.5f, 0}); // clear of the wheel
  auto wheel = sphereBody({0, 0, 0}, 0.4f);
  auto j = std::make_shared<DoubleAxisHingeJoint>();
  j->setBody1(wheel);
  j->setBody2(base);
  j->setAxis1({0, 1, 0});
  j->setAxis2({1, 0, 0});
  j->setDesiredAngularVelocity2(3.0f);
  j->setMaxTorque2(50.0f);
  j->setForceOutput(MFString{"ALL"});
  Sim sim(MFNode{base, wheel}, MFNode{j}, {0, 0, 0});
  sim.run(60);
  std::fprintf(stderr, "[dah] hinge2AngleRate=%f hinge1AngleRate=%f\n", j->getHinge2AngleRate(),
               j->getHinge1AngleRate());
  CHECK(std::fabs(j->getHinge2AngleRate() - 3.0f) < 0.05f);
  CHECK(std::fabs(j->getHinge1AngleRate()) < 0.05f);

  // A run-time change of the desired velocity takes effect.
  j->setDesiredAngularVelocity2(-1.0f);
  sim.run(30);
  CHECK(std::fabs(j->getHinge2AngleRate() + 1.0f) < 0.05f);
}

TEST_CASE("DoubleAxisHingeJoint steering stops at its limits") {
  auto base = fixedBody({0, 1.5f, 0}); // clear of the wheel
  auto wheel = sphereBody({0, 0, 0}, 0.4f);
  wheel->setTorques(MFVec3f{SFVec3f{0, 1.0f, 0}}); // steer about axis1
  auto j = std::make_shared<DoubleAxisHingeJoint>();
  j->setBody1(wheel);
  j->setBody2(base);
  j->setAxis1({0, 1, 0});
  j->setAxis2({1, 0, 0});
  j->setMinAngle1(-0.4f);
  j->setMaxAngle1(0.4f);
  j->setForceOutput(MFString{"hinge1Angle"});
  Sim sim(MFNode{base, wheel}, MFNode{j}, {0, 0, 0});
  sim.run(120);
  std::fprintf(stderr, "[dah] hinge1Angle at the stop=%f\n", j->getHinge1Angle());
  CHECK(j->getHinge1Angle() > 0.35f);
  CHECK(j->getHinge1Angle() < 0.45f);
}

TEST_CASE("DoubleAxisHingeJoint suspension sags under load") {
  auto sag = [](float k) {
    auto base = fixedBody({0, 1.5f, 0}); // clear of the wheel
    auto wheel = sphereBody({0, 0, 0}, 0.3f, 2.0f);
    auto j = std::make_shared<DoubleAxisHingeJoint>();
    j->setBody1(wheel);
    j->setBody2(base);
    j->setAxis1({0, 1, 0});
    j->setAxis2({1, 0, 0});
    j->setSuspensionForce(k);
    j->setSuspensionErrorCorrection(1.0f);
    Sim sim(MFNode{base, wheel}, MFNode{j}, {0, -9.8f, 0});
    sim.run(240);
    return -wheel->getPosition().y;
  };
  const float rigid = sag(0.0f), sprung = sag(400.0f);
  std::fprintf(stderr, "[dah] sag rigid=%f sprung=%f (mg/k=%f)\n", rigid, sprung,
               2.0f * 9.8f / 400.0f);
  CHECK(rigid < 0.005f);
  CHECK(std::fabs(sprung - 2.0f * 9.8f / 400.0f) < 0.01f);
}

TEST_CASE("MotorJoint torques spin body1 and report the motor angle") {
  auto body = sphereBody({0, 0, 0});
  auto m = std::make_shared<MotorJoint>();
  m->setBody1(body);
  m->setAutoCalcUnchecked(true);
  m->setEnabledAxes(1);
  m->setMotor1Axis({0, 0, 1});
  m->setAxis1Torque(0.02f);
  m->setForceOutput(MFString{"ALL"});
  Sim sim(MFNode{body}, MFNode{m}, {0, 0, 0});
  sim.run(30);
  const float spin = angleAbout(body->getOrientation(), {0, 0, 1});
  std::fprintf(stderr, "[motor] spin=%f motor1Angle=%f rate=%f\n", spin, m->getMotor1Angle(),
               m->getMotor1AngleRate());
  CHECK(spin > 0.05f);
  CHECK(std::fabs(m->getMotor1Angle() - spin) < 1e-3f);
  CHECK(m->getMotor1AngleRate() > 0.0f);
}

TEST_CASE("MotorJoint motor1Axis stays put in the world while body1 turns (§37.4.9)") {
  auto body = sphereBody({0, 0, 0});
  body->setAngularVelocity({3, 0, 0}); // a quarter turn in about 31 frames
  auto m = std::make_shared<MotorJoint>();
  m->setBody1(body);
  m->setMotor1Axis({0, 0, 1});
  m->setAxis1Torque(0.1f);
  Sim sim(MFNode{body}, MFNode{m}, {0, 0, 0});
  sim.run(30);
  const SFVec3f spin = body->getAngularVelocity();
  CHECK(spin.x == doctest::Approx(3.0f).epsilon(0.01));
  CHECK(std::fabs(spin.y) < 0.01f);
  CHECK(spin.z > 0.05f);
}

TEST_CASE("a SliderJoint holds a body that is far from the origin and from body1") {
  // The joint catches a body that already moves across its axis.
  auto stray = [](const SFNode &base) {
    auto slide = sphereBody({6, 2, 0});
    slide->setLinearVelocity({0, 1, 1});
    auto s = std::make_shared<SliderJoint>();
    s->setBody1(base);
    s->setBody2(slide);
    s->setAxis({0, 1, 0});
    s->setMinSeparation(-90.0f);
    s->setMaxSeparation(90.0f);
    Sim sim(base ? MFNode{base, slide} : MFNode{slide}, MFNode{s}, {0, 0, 0});
    float most = 0.0f;
    for (int i = 0; i < 60; ++i) {
      sim.run(1);
      const SFVec3f p = slide->getPosition();
      most = std::max({most, std::fabs(p.x - 6.0f), std::fabs(p.z)});
    }
    CHECK(slide->getPosition().y == doctest::Approx(3.0f).epsilon(0.01));
    return most;
  };
  CHECK(stray(nullptr) < 2e-3f);
  CHECK(stray(fixedBody({1, -4, 5})) < 2e-3f);
}

TEST_CASE("SliderJoint sliderForce drives the body to the stop") {
  auto travel = [](float bounce, float *peak) {
    auto base = fixedBody({-0.6f, 0, 0}); // behind the slide, on the axis
    auto slide = sphereBody({0, 0, 0});
    auto s = std::make_shared<SliderJoint>();
    s->setBody1(base);
    s->setBody2(slide);
    s->setAxis({1, 0, 0});
    s->setMinSeparation(0.0f);
    s->setMaxSeparation(0.5f);
    s->setStopBounce(bounce);
    s->setSliderForce(4.0f);
    s->setForceOutput(MFString{"separation", "separationRate"});
    Sim sim(MFNode{base, slide}, MFNode{s}, {0, 0, 0});
    float maxSep = 0.0f;
    for (int i = 0; i < 90; ++i) {
      sim.run(1);
      maxSep = std::max(maxSep, s->getSeparation());
    }
    if (peak) *peak = maxSep;
    std::fprintf(stderr, "[slider] bounce=%g separation=%f x=%f peak=%f\n", bounce,
                 s->getSeparation(), slide->getPosition().x, maxSep);
    CHECK(std::fabs(s->getSeparation() - slide->getPosition().x) < 1e-4f);
    return s->getSeparation();
  };
  float peakHard = 0.0f;
  const float hard = travel(0.0f, &peakHard);
  CHECK(std::fabs(hard - 0.5f) < 0.02f);
  CHECK(peakHard < 0.53f);
}

TEST_CASE("SingleAxisHingeJoint stopBounce rebounds off the stop") {
  auto rebound = [](float bounce) {
    auto body = sphereBody({0, 0, 0}, 0.5f);
    body->setAngularVelocity({0, 0, 4}); // spins about the hinge axis
    auto h = std::make_shared<SingleAxisHingeJoint>();
    h->setBody1(body);
    h->setAxis({0, 0, 1});
    h->setMinAngle(-3.14159f);
    h->setMaxAngle(0.3f);
    h->setStopBounce(bounce);
    h->setForceOutput(MFString{"angle", "angleRate"});
    Sim sim(MFNode{body}, MFNode{h}, {0, 0, 0});
    float minRate = 0.0f, maxAngle = -10.0f;
    for (int i = 0; i < 60; ++i) {
      sim.run(1);
      minRate = std::min(minRate, h->getAngleRate());
      maxAngle = std::max(maxAngle, h->getAngle());
    }
    std::fprintf(stderr, "[hinge] bounce=%g minRate=%f maxAngle=%f\n", bounce, minRate, maxAngle);
    return minRate;
  };
  const float dead = rebound(0.0f), bouncy = rebound(0.9f);
  CHECK(dead > -0.5f);   // a hard stop absorbs the swing
  CHECK(bouncy < -1.0f); // a bouncy stop sends it back
}
