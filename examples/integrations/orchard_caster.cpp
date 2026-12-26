// Set a picking cart's caster for a narrow orchard row. Estimate static
// compression from the spring setting and compare the tread with the rut.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Mount final : sdk::PhysicsBackend {
  ConstraintDesc joint;
  int adjustments = 0, remounts = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    joint = d;
    return 4;
  }
  bool updateConstraint(WorldHandle, ConstraintHandle h,
                        const ConstraintDesc &d) override {
    ++adjustments;
    joint = d;
    return h == 4;
  }
  bool replaceConstraint(WorldHandle, ConstraintHandle h,
                         const ConstraintDesc &d) override {
    ++remounts;
    joint = d;
    return h == 4;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = w = {};
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &r) const override {
    p = {.55f, .2f, 0};
    r = {0, 1, 0, 0};
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void step(WorldHandle, double) override {}
};

int main() {
  auto mount = std::make_shared<Mount>();
  sdk::SessionOptions options;
  options.physics.backend = mount;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection constantForceMix=".002">
   <RigidBody DEF="Wheel" containerField="bodies" position=".55 .2 0"/>
   <DoubleAxisHingeJoint DEF="Fork" containerField="joints" axis1="0 1 0" axis2="1 0 0" anchorPoint=".55 .2 0"
    minAngle1="-.4" maxAngle1=".4" stop1Bounce=".15" stop1ConstantForceMix=".003" stop1ErrorCorrection=".6"
    suspensionForce="3000" suspensionErrorCorrection=".7">
    <RigidBody USE="Wheel" containerField="body2"/>
   </DoubleAxisHingeJoint>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto &j = mount->joint;
  if (j.kind != ConstraintDesc::Kind::DoubleAxisHinge || !j.reversed ||
      j.stopBounce != .15f || j.stopConstantForceMix != .003f ||
      j.stopErrorCorrection != .6f || j.suspensionErrorCorrection != .7f ||
      j.constantForceMix != .002f)
    return 1;
  auto audit = [&](double t, double expectedSag, double expectedGap) {
    s->tick(t);
    const double sag = 150000 / j.suspensionForce; // 150 N load, result in mm.
    const double gap = 650 - (1000 * j.anchor.x + 60); // 120 mm tread.
    std::cout << "Compression " << sag << " mm, side clearance " << gap
              << " mm, adjustments " << mount->adjustments << ", remounts "
              << mount->remounts << '\n';
    return std::abs(sag - expectedSag) < .001 &&
           std::abs(gap - expectedGap) < .001;
  };
  const auto fork = s->scene().defs.at("Fork");
  if (!audit(.1, 50, 40))
    return 1;
  if (s->context().postEvent(fork.get(), "set_suspensionForce", 6000.f) !=
          sdk::FieldWriteResult::Ok ||
      !audit(.2, 25, 40))
    return 1;
  if (s->context().postEvent(fork.get(), "set_anchorPoint",
                             SFVec3f{.62f, .2f, 0}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  return !(audit(.3, 25, -30) && mount->adjustments == 1 &&
           mount->remounts == 1);
}
