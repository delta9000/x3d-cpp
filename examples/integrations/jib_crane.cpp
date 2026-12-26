// Survey the ground track of a level, six-metre jib from synthetic slew
// readings. The mast is fixed and the luffing pin travels with the jib.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto yard = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection gravity="0 0 0">
    <RigidBody DEF="Jib" containerField="bodies" position="2 5 1"/>
    <UniversalJoint DEF="Swivel" containerField="joints" anchorPoint="2 5 1"
        axis1="0 1 0" axis2="1 0 0" forceOutput='"body1Axis" "body2Axis"'>
      <RigidBody USE="Jib" containerField="body2"/>
    </UniversalJoint>
  </RigidBodyCollection>
</Scene></X3D>)";

struct SlewReplay final : sdk::PhysicsBackend {
  float bearing = 0;
  SFVec3f base{};
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &p, const SFRotation &,
                     const SFVec3f &, const SFVec3f &) override {
    base = p;
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    if (d.kind != ConstraintDesc::Kind::Universal || d.anchor != base ||
        d.axis.y != 1 || d.axis2.x != 1)
      throw std::runtime_error("incorrect mast or pin");
    return 1;
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &q) const override {
    p = base;
    q = {0, 1, 0, bearing};
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = w = {0, 0, 0};
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double) override {}
};
} // namespace

int main() try {
  auto replay = std::make_shared<SlewReplay>();
  sdk::SessionOptions options;
  options.physics.backend = replay;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(yard, sdk::Encoding::XML), options);
  session->tick(0);
  const auto swivel = session->scene().defs.at("Swivel");
  const auto pin = [&] {
    return sdk::readField<SFVec3f>(*swivel, "body2Axis").value();
  };
  const auto survey = [&](double time, double expectedX, double expectedZ) {
    session->tick(time);
    const auto mast = sdk::readField<SFVec3f>(*swivel, "body1Axis").value();
    const auto axle = pin();
    // Initial frames align with world axes. The level jib points along mast ×
    // axle.
    const double x = replay->base.x + 6 * (mast.y * axle.z - mast.z * axle.y);
    const double z = replay->base.z + 6 * (mast.x * axle.y - mast.y * axle.x);
    std::cout << "Slew " << replay->bearing << " rad, hook ground position ("
              << x << ", " << z << ") m\n";
    if (!(std::hypot(x - expectedX, z - expectedZ) < 1e-5))
      throw std::runtime_error("hook missed its survey mark");
  };
  const auto selectOutputs = [&](const x3d::core::MFString &names) {
    if (session->context().postEvent(swivel.get(), "set_forceOutput", names) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("cannot change swivel telemetry");
  };
  survey(.1, 2, -5);
  const auto initial = pin();
  selectOutputs({"body1Axis"});
  replay->bearing = std::numbers::pi_v<float> / 2;
  session->tick(.2);
  if (pin() != initial)
    throw std::runtime_error("unrequested axis changed");
  std::cout << "Pin output paused at (" << pin().x << ", " << pin().z
            << ") in XZ\n";
  selectOutputs({"body1Axis", "body2Axis"});
  survey(.3, -4, 1);
  replay->bearing = std::numbers::pi_v<float>;
  survey(.4, 2, 7);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Jib survey failed: " << error.what() << '\n';
  return 1;
}
