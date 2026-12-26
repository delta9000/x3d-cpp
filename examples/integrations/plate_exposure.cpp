// Gate a simulated photographic exposure on a rail-mounted plate camera.
// Feed a sampled vibration trace into the SDK's own settling timer.
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Rail final : sdk::PhysicsBackend {
  float drift = 0, tilt = 0;
  bool active = true;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    return 1;
  }
  void setBodyActive(WorldHandle, BodyHandle, bool on) override { active = on; }
  bool isBodyActive(WorldHandle, BodyHandle) const override { return active; }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = {drift, 0, 0};
    w = {0, 0, tilt};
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
  auto rail = std::make_shared<Rail>();
  sdk::SessionOptions options;
  options.physics.backend = rail;
  options.physics.fixedStep = .125;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection DEF="Bench" autoDisable="true" gravity="0 0 0"
   disableLinearSpeed=".001" disableAngularSpeed=".01" disableTime=".25">
   <RigidBody DEF="Plate" autoDisable="true" containerField="bodies"
     disableLinearSpeed="0" disableAngularSpeed=".002" disableTime=".375"/>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto &defs = s->scene().defs;
  const auto &plate =
      dynamic_cast<const x3d::nodes::RigidBody &>(*defs.at("Plate"));
  auto ready = [&] { return !s->physics()->bodyState(plate).value().awake; };
  // A brief twist lies inside the bench tolerance but outside the plate's.
  rail->drift = .001f;
  s->tick(.25);
  if (ready())
    return 1;
  rail->tilt = .003f;
  s->tick(.375);
  rail->tilt = .002f;
  s->tick(.625);
  if (ready())
    return 1;
  s->tick(.75);
  if (!ready())
    return 1;
  std::cout << "Exposure ready at " << s->context().now() << " s, drift "
            << rail->drift * 1000 << " mm/s, twist " << rail->tilt * 1000
            << " mrad/s\n";
  if (s->context().postEvent(defs.at("Bench").get(), "set_autoDisable",
                             false) != sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(.875);
  std::cout << "Continuous tracking awake " << !ready() << '\n';
  return ready();
}
