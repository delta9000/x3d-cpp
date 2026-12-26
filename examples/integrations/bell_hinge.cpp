// Replay shaft encoder readings to check the two stops on a swinging bell.
// The SDK's joint driver computes angle and rate. No dynamics are simulated.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto belfry = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection>
    <RigidBody DEF="Bell" containerField="bodies" position="0 3 0" mass="42"/>
    <SingleAxisHingeJoint DEF="Yoke" containerField="joints" axis="0 0 1"
        anchorPoint="0 3 0" minAngle="-.4" maxAngle=".65"
        forceOutput='"angle" "angleRate"'>
      <RigidBody USE="Bell" containerField="body2"/>
    </SingleAxisHingeJoint>
  </RigidBodyCollection>
</Scene></X3D>)";

struct Encoder final : sdk::PhysicsBackend {
  float shaft = 0, speed = 0;
  ConstraintDesc stop;
  SFVec3f pivot{};
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &p, const SFRotation &,
                     const SFVec3f &, const SFVec3f &) override {
    pivot = p;
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    stop = d;
    return 1;
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &q) const override {
    p = pivot;
    q = {0, 0, 1, shaft};
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = {0, 0, 0};
    w = {0, 0, speed};
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double) override {}
};
} // namespace

int main() try {
  auto encoder = std::make_shared<Encoder>();
  sdk::SessionOptions options;
  options.physics.backend = encoder;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(belfry, sdk::Encoding::XML), options);
  session->tick(0);
  const auto yoke = session->scene().defs.at("Yoke");
  const float lo = sdk::readField<float>(*yoke, "minAngle").value();
  const float hi = sdk::readField<float>(*yoke, "maxAngle").value();
  // body1 is the world, so the backend receives limits for the opposite sense.
  const auto &stop = encoder->stop;
  if (session->physics()->jointCount() != 1 ||
      stop.kind != ConstraintDesc::Kind::Hinge || !stop.reversed ||
      stop.minLimit != -.65f || stop.maxLimit != .4f ||
      stop.anchor != encoder->pivot || stop.axis.z != 1)
    throw std::runtime_error("shaft stops do not match the mounting");

  const auto sample = [&](double time, float shaft, float speed,
                          float expected) {
    encoder->shaft = shaft;
    encoder->speed = speed;
    session->tick(time);
    const float angle = sdk::readField<float>(*yoke, "angle").value();
    const float rate = sdk::readField<float>(*yoke, "angleRate").value();
    const float margin = std::min(angle - lo, hi - angle);
    std::cout << time << " s, shaft " << shaft << " rad, hinge " << angle
              << " rad at " << rate << " rad/s, stop margin " << margin
              << " rad\n";
    if (!(std::abs(angle + shaft) < 1e-6 && std::abs(rate + speed) < 1e-6 &&
          std::abs(margin - expected) < 1e-6))
      throw std::runtime_error("incorrect stop reading");
  };
  sample(.2, .30f, 1, .10f);
  sample(.4, .40f, 0, 0); // At the positive shaft stop.
  sample(.6, .20f, -2, .20f);
  sample(.8, -.25f, -2.5f, .40f);
  sample(1, -.65f, -1, 0);
  sample(1.1, -.70f, 0, -.05f); // A worn stop permits 50 mrad of overtravel.
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Bell hinge failed: " << error.what() << '\n';
  return 1;
}
