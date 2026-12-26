// Time a stage illusion. A paper moon is held in standby, suspended
// for one cue, then dropped in slow motion under artificial gravity.
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;
struct Drop final : sdk::PhysicsBackend {
  double y = 0, v = 0, g = 0, factor = 1;
  bool on = true;
  WorldHandle createWorld(const SFVec3f &gravity) override {
    g = gravity.y;
    return 1;
  }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &p, const SFRotation &,
                     const SFVec3f &, const SFVec3f &) override {
    y = p.y;
    return 1;
  }
  void setBodyEnabled(WorldHandle, BodyHandle, bool active) override {
    on = active;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float f) override {
    factor = f;
  }
  void step(WorldHandle, double dt) override {
    if (!on)
      return;
    y += dt * (v + .5 * g * factor * dt);
    v += g * factor * dt;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &linear,
                       SFVec3f &spin) const override {
    linear = {0, float(v), 0};
    spin = {};
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &r) const override {
    p = {0, float(y), 0};
    r = {0, 0, 1, 0};
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override {
    return 0;
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
};
int main() {
  sdk::SessionOptions options;
  auto drop = std::make_shared<Drop>();
  options.physics.backend = drop;
  options.physics.fixedStep = .125;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection DEF="Stage" enabled="false" gravity="0 -8 0">
  <RigidBody DEF="Moon" containerField="bodies" enabled="false" useGlobalGravity="false" position="0 3 0"/>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  auto &defs = session->scene().defs;
  const auto &moon =
      dynamic_cast<const x3d::nodes::RigidBody &>(*defs.at("Moon"));
  auto cue = [&](const char *actor, const char *field, double time) {
    if (session->context().postEvent(defs.at(actor).get(), field, true) !=
        sdk::FieldWriteResult::Ok)
      return false;
    session->tick(time);
    return true;
  };
  session->tick(0);
  if (drop->g != 0 || !cue("Stage", "set_enabled", .125) || drop->on ||
      session->physics()->bodyState(moon))
    return 1;
  if (!cue("Moon", "set_enabled", .25) || !drop->on || drop->factor != 0 ||
      moon.getPosition().y != 3)
    return 1;
  if (!cue("Moon", "set_useGlobalGravity", .375) ||
      moon.getPosition().y != 2.9375f)
    return 1;
  session->tick(.625);
  const auto fall = 3 - moon.getPosition().y;
  std::cout << "Moon descends " << fall << " m in 375 ms, speed "
            << -moon.getLinearVelocity().y << " m/s\n";
  return !(fall == .5625f && moon.getLinearVelocity().y == -3);
}
