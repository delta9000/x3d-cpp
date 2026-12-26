// Predict when a mail slot will obstruct a 10 mm envelope. This one-axis
// backend integrates free swing and projects excess travel at the open stop.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;
struct Flap final : sdk::PhysicsBackend {
  float angle = 0, rate = 0;
  ConstraintDesc hinge;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &w) override {
    rate = w.z;
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    hinge = d;
    return 1;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = {};
    w = {0, 0, rate};
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &r) const override {
    p = {};
    r = {0, 0, 1, angle};
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double dt) override {
    angle += static_cast<float>(rate * dt);
    if (angle > hinge.maxLimit) {
      angle -= hinge.stopErrorCorrection * (angle - hinge.maxLimit);
      if (rate > 0)
        rate *= -hinge.stopBounce;
    }
  }
};
int main() {
  auto model = std::make_shared<Flap>();
  sdk::SessionOptions options;
  options.physics.backend = model;
  options.physics.fixedStep = .125;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection gravity="0 0 0">
  <RigidBody DEF="Door" containerField="bodies" angularVelocity="0 0 1"/>
  <SingleAxisHingeJoint DEF="Pin" containerField="joints" axis="0 0 1" minAngle="0" maxAngle=".1"
    stopBounce=".5" stopErrorCorrection=".6" forceOutput='"angle" "angleRate"'>
   <MetadataInteger containerField="metadata" name="leafLength" reference="urn:letterbox:mm" value="150"/>
   <RigidBody USE="Door" containerField="body1"/>
  </SingleAxisHingeJoint>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  const auto &pin = dynamic_cast<const x3d::nodes::SingleAxisHingeJoint &>(
      *session->scene().defs.at("Pin"));
  const int arm =
      sdk::readField<x3d::core::MFInt32>(*pin.getMetadata(), "value")
          .value()
          .at(0);
  session->tick(0);
  session->tick(.125);
  const double open = arm * std::sin(pin.getAngle());
  session->tick(.25);
  const double returning = arm * std::sin(pin.getAngle());
  std::cout << "Slot opening " << open << " mm, on rebound " << returning
            << " mm at " << pin.getAngleRate() << " rad/s\n";
  return !(model->hinge.kind == ConstraintDesc::Kind::Hinge &&
           !model->hinge.reversed && std::abs(open - 16.4667) < .001 &&
           std::abs(returning - 7.12232) < .001 && pin.getAngleRate() == -.5f &&
           open > 10 && returning < 10);
}
