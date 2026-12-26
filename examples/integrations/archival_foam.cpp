// Estimate the compression of a display pad under a ceramic artefact.
// Use the recorded solver settings and a static single-point spring model.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <optional>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Pad final : sdk::PhysicsBackend {
  ContactSoftness soft;
  SolverSettings solver;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    return 1;
  }
  void setContactSoftness(WorldHandle, const ContactSoftness &params) override {
    soft = params;
  }
  void setSolverSettings(WorldHandle, const SolverSettings &settings) override {
    solver = settings;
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
  auto pad = std::make_shared<Pad>();
  sdk::SessionOptions options;
  options.physics.backend = pad;
  options.physics.fixedStep = .01;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection constantForceMix=".01" errorCorrection=".5" contactSurfaceThickness=".001"
    maxCorrectionSpeed=".6" preferAccuracy="true">
  <RigidBody containerField="bodies" mass="1"/>
  <CollisionCollection DEF="Foam" containerField="collider" description="Display pad"
   appliedParameters='"CONSTANT_FORCE" "ERROR_REDUCTION" "BOUNCE"'
   softnessConstantForceMix=".04" softnessErrorCorrection=".4" bounce=".2" minBounceSpeed=".03"/>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  auto depth = [&](double load) -> std::optional<double> {
    const auto &q = pad->soft;
    const double ceiling = q.maxCorrectionSpeed / q.constantForceMix;
    std::cout << "Support limit " << ceiling << " N at load " << load << " N";
    if (load > ceiling) {
      std::cout << ", overload\n";
      return {};
    }
    const double spring =
        q.errorCorrection / (s->physics()->fixedStep() * q.constantForceMix);
    const double mm =
        1000 * (pad->solver.contactSurfaceThickness + load / spring);
    std::cout << ", compression " << mm << " mm\n";
    return mm;
  };
  if (!pad->solver.preferAccuracy || pad->solver.minBounceSpeed != .03f ||
      !(std::abs(depth(10).value_or(-1) - 11) < .001) || depth(20))
    return 1;
  // Remove material overrides to compare against the collection's settings.
  if (s->context().postEvent(s->scene().defs.at("Foam").get(),
                             "set_appliedParameters", x3d::core::MFString{}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(.01);
  return !(pad->solver.minBounceSpeed < 0 &&
           std::abs(depth(20).value_or(-1) - 5) < .001);
}
