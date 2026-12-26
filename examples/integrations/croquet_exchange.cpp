// A head-on roquet. The SDK solves the contact, this recorder applies only
// the axial impulses and holds the positions at the instant of impact.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Lawn final : sdk::PhysicsBackend {
  std::array<BodyDynamics, 2> balls{};
  unsigned count = 0, strikes = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &mass,
                     bool, const SFVec3f &p, const SFRotation &,
                     const SFVec3f &v, const SFVec3f &) override {
    auto &ball = balls.at(count);
    ball.inverseMass = 1 / mass.mass;
    ball.centerOfMass = p;
    ball.linearVelocity = v;
    return ++count;
  }
  bool getBodyDynamics(WorldHandle, BodyHandle h,
                       BodyDynamics &out) const override {
    out = balls.at(h - 1);
    return true;
  }
  void applyImpulse(WorldHandle, BodyHandle h, const SFVec3f &j,
                    const SFVec3f &) override {
    auto &ball = balls.at(h - 1);
    ball.linearVelocity.x += j.x * ball.inverseMass;
    ++strikes;
  }
  void getBodyVelocity(WorldHandle, BodyHandle h, SFVec3f &v,
                       SFVec3f &w) const override {
    v = balls.at(h - 1).linearVelocity;
    w = {};
  }
  void getBodyTransform(WorldHandle, BodyHandle h, SFVec3f &p,
                        SFRotation &r) const override {
    p = balls.at(h - 1).centerOfMass;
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
  auto lawn = std::make_shared<Lawn>();
  sdk::SessionOptions options;
  options.physics.backend = lawn;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection DEF="Game" gravity="0 0 0" constantForceMix="0">
    <RigidBody DEF="Red" mass=".5" position="-.046 0 0" linearVelocity="2 0 0" containerField="bodies"/>
    <RigidBody DEF="Blue" mass=".5" position=".046 0 0" containerField="bodies"/>
  </RigidBodyCollection>
  <Script><field name="hits" type="MFNode" accessType="initializeOnly">
    <Contact DEF="Hit" appliedParameters='"BOUNCE"' bounce=".75" minBounceSpeed=".2" contactNormal="1 0 0" position="0 0 0">
      <RigidBody USE="Red" containerField="body1"/><RigidBody USE="Blue" containerField="body2"/>
    </Contact>
    <Contact DEF="Echo" contactNormal="1 0 0">
      <RigidBody USE="Red" containerField="body1"/><RigidBody USE="Red" containerField="body2"/>
    </Contact>
  </field></Script>
 </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto &defs = s->scene().defs;
  if (s->context().postEvent(
          defs.at("Game").get(), "set_contacts",
          x3d::core::MFNode{defs.at("Hit"), defs.at("Echo")}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(.05);
  auto speed = [&](const char *id) {
    return sdk::readField<SFVec3f>(*defs.at(id), "linearVelocity").value().x;
  };
  double a = speed("Red"), b = speed("Blue");
  double loss = 1 - .25 * (a * a + b * b);
  std::cout << "Red " << a << " m/s, blue " << b << " m/s, lost " << loss
            << " J, ignored " << s->physics()->ignoredContactCount()
            << " self-contact\n";
  if (s->physics()->lastAppliedContactCount() != 1 ||
      s->physics()->ignoredContactCount() != 1 || lawn->strikes != 2)
    return 1;
  s->tick(.1);
  return !(s->physics()->lastAppliedContactCount() == 0 &&
           std::abs(a + b - 2) < 1e-6 && std::abs(b - a - 1.5) < 1e-6 &&
           std::abs(loss - .21875) < 1e-6);
}
