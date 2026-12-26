// Bench test a satellite's three-axis reaction wheel assembly. Replay a
// constant relative spin and measure mechanical power through both bodies.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Dyno final : sdk::PhysicsBackend {
  std::array<SFVec3f, 2> spin{}, torque{};
  unsigned count = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &w) override {
    spin.at(count) = w;
    return ++count;
  }
  void getBodyVelocity(WorldHandle, BodyHandle h, SFVec3f &v,
                       SFVec3f &w) const override {
    v = {};
    w = spin.at(h - 1);
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &r) const override {
    p = {};
    r = {0, 1, 0, 0};
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override {
    return 0;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void applyForce(WorldHandle, BodyHandle h, const SFVec3f &,
                  const SFVec3f &t) override {
    torque.at(h - 1) = t;
  }
  void step(WorldHandle, double) override {}
};

int main() {
  auto bench = std::make_shared<Dyno>();
  sdk::SessionOptions options;
  options.physics.backend = bench;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection gravity="0 0 0">
  <RigidBody DEF="Pack" containerField="bodies" angularVelocity="11 19 32"/>
  <RigidBody DEF="Bus" containerField="bodies" angularVelocity="1 -1 2"/>
  <MotorJoint DEF="Drive" containerField="joints" enabledAxes="3" autoCalc="false" forceOutput='"ALL"'
    motor1Axis="1 0 0" motor2Axis="0 1 0" motor3Axis="0 0 1" axis1Torque=".2" axis2Torque=".3" axis3Torque="-.1"
    axis1Angle=".2" axis2Angle=".4" axis3Angle=".6">
   <RigidBody USE="Pack" containerField="body1"/><RigidBody USE="Bus" containerField="body2"/>
  </MotorJoint>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  const auto &defs = s->scene().defs;
  const auto drive = defs.at("Drive");
  s->tick(0);
  auto power = [&](double t, double target) {
    s->tick(t);
    const auto [a, b] = bench->torque;
    const auto read = [&](const char *field) {
      return sdk::readField<float>(*drive, field).value();
    };
    double watts = a.x * read("motor1AngleRate") +
                   a.y * read("motor2AngleRate") +
                   a.z * read("motor3AngleRate");
    std::cout << t << " s, wheel power " << watts << " W, bus torque " << b.x
              << ", " << b.y << ", " << b.z << " N m\n";
    return a.x == -b.x && a.y == -b.y && a.z == -b.z &&
           std::abs(watts - target) < 1e-5 && read("motor3Angle") == .6f;
  };
  if (!power(.1, 5))
    return 1;
  // Disconnect the regenerating Z axis, then remove the wheel pack.
  if (s->context().postEvent(drive.get(), "set_enabledAxes",
                             x3d::core::SFInt32{2}) !=
          sdk::FieldWriteResult::Ok ||
      !power(.2, 8))
    return 1;
  if (s->context().postEvent(defs.at("Pack").get(), "set_enabled", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  return !(power(.3, 0) && s->physics()->bodyCount() == 1);
}
