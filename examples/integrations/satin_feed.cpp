// Sample a textile feed dog at first grip. Resolve warp slip and weft
// traction separately for a point mass, with the fabric initially at rest.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Grip final : sdk::PhysicsBackend {
  BodyDynamics state;
  SFVec3f impulse{};
  WorldHandle createWorld(const SFVec3f &g) override {
    state.linearAcceleration = g;
    return 1;
  }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &m,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    state.inverseMass = 1 / m.mass;
    return 1;
  }
  bool getBodyDynamics(WorldHandle, BodyHandle,
                       BodyDynamics &d) const override {
    d = state;
    return true;
  }
  void applyImpulse(WorldHandle, BodyHandle, const SFVec3f &j,
                    const SFVec3f &) override {
    impulse = j;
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
  auto grip = std::make_shared<Grip>();
  sdk::SessionOptions options;
  options.physics.backend = grip;
  options.physics.fixedStep = .1;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection DEF="Table" gravity="0 -10 0" iterations="1" constantForceMix="0">
    <RigidBody DEF="Cloth" containerField="bodies" mass=".5"/>
  </RigidBodyCollection>
  <Script><field name="stroke" type="SFNode" accessType="initializeOnly">
    <Contact DEF="Dog" contactNormal="0 1 0" frictionDirection="1 0 0"
      appliedParameters='"FRICTION_COEFFICIENT-2" "USER_FRICTION" "SLIP-1" "SPEED-1" "SPEED-2"'
      frictionCoefficients=".5 .15" surfaceSpeed=".33 .25" slipCoefficients=".1 .4">
      <RigidBody USE="Cloth" containerField="body2"/>
    </Contact>
  </field></Script>
 </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto &defs = s->scene().defs;
  if (s->context().postEvent(defs.at("Table").get(), "set_contacts",
                             x3d::core::MFNode{defs.at("Dog")}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(.05);
  if (s->physics()->lastSubstepCount() != 0 || grip->impulse.y != 0)
    return 1;
  s->tick(.1);
  const auto j = grip->impulse;
  const double warp = j.x * grip->state.inverseMass,
               weft = -j.z * grip->state.inverseMass;
  std::cout << "Feed " << warp << " m/s, cross-feed " << weft
            << " m/s, normal impulse " << j.y << " N s\n";
  // Requested warp speed less 0.1 m/s per newton of traction. The second
  // tangent points along -Z and reaches its Coulomb limit first.
  return !(s->physics()->lastAppliedContactCount() == 1 &&
           std::abs(j.y - .5) < 1e-6 && std::abs(warp - .22) < 1e-6 &&
           std::abs(weft - .15) < 1e-6);
}
