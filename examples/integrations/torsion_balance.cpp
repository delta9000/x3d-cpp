// Compare a measured tensor and a uniform cone model for the bob of a
// torsion balance. The host computes small-angle periods from SDK mass data.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Balance final : sdk::PhysicsBackend {
  MassProperties bob;
  int rebuilds = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &m,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    bob = m;
    return 1;
  }
  bool rebuildBody(WorldHandle, BodyHandle h, const ShapeDesc &,
                   const MassProperties &m, bool) override {
    bob = m;
    ++rebuilds;
    return h == 1;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = w = {};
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
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void step(WorldHandle, double) override {}
};

int main() {
  auto scale = std::make_shared<Balance>();
  sdk::SessionOptions options;
  options.physics.backend = scale;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection>
  <RigidBody DEF="Bob" containerField="bodies" mass="2" centerOfMass=".1 0 0"
    inertia=".08 0 0  0 .076 0  0 0 .08">
   <Cone containerField="massDensityModel" bottomRadius=".2" height=".5"/>
  </RigidBody>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto bob = s->scene().defs.at("Bob");
  auto verify = [&](double t, double expected) {
    s->tick(t);
    const auto &m = scale->bob;
    const auto [x, y, z] = m.centerOfMass;
    // Parallel axis correction for a wire along Y, stiffness 0.024 N m/rad.
    const double moment = m.inertia.matrix[1][1] + m.mass * (x * x + z * z);
    const double period = 2 * std::numbers::pi * std::sqrt(moment / .024);
    std::cout << "Offset " << x * 1000 << " mm, axial inertia " << moment
              << " kg m^2, period " << period << " s\n";
    return m.overrideInertia && std::abs(period - expected) < 1e-5;
  };
  if (!verify(.1, 12.566371))
    return 1;
  // Identity requests the density model. For a cone, Iyy = 3 m r²/10.
  SFMatrix3f identity{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  if (s->context().postEvent(bob.get(), "set_inertia", identity) !=
          sdk::FieldWriteResult::Ok ||
      !verify(.2, 8.507473))
    return 1;
  if (s->context().postEvent(bob.get(), "set_centerOfMass", SFVec3f{}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  return !(verify(.3, 6.283185) && scale->rebuilds == 2);
}
