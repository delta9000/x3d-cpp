// Wind rig for a 10 g model of a winged seed. Audit whether one coarse
// integration step can reverse the initial drift or spin through drag alone.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Rig final : sdk::PhysicsBackend {
  BodyDynamics sample;
  float thrust = 0, turn = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &m,
                     bool, const SFVec3f &, const SFRotation &,
                     const SFVec3f &v, const SFVec3f &w) override {
    if (!m.overrideInertia)
      return 0;
    sample.inverseMass = 1 / m.mass;
    for (int i = 0; i < 3; i++)
      sample.inverseInertia.matrix[i][i] = 1 / m.inertia.matrix[i][i];
    sample.linearVelocity = v;
    sample.angularVelocity = w;
    return 1;
  }
  bool getBodyDynamics(WorldHandle, BodyHandle,
                       BodyDynamics &d) const override {
    d = sample;
    return true;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = sample.linearVelocity;
    w = sample.angularVelocity;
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
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &f,
                  const SFVec3f &t) override {
    thrust = f.x;
    turn = t.y;
  }
  void step(WorldHandle, double dt) override {
    sample.linearVelocity.x +=
        static_cast<float>(thrust * dt * sample.inverseMass);
    sample.angularVelocity.y +=
        static_cast<float>(turn * dt * sample.inverseInertia.matrix[1][1]);
  }
};

int main() {
  auto rig = std::make_shared<Rig>();
  sdk::SessionOptions options;
  options.physics.backend = rig;
  options.physics.fixedStep = .125;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection gravity="0 0 0">
   <RigidBody DEF="Seed" containerField="bodies" mass=".01" linearVelocity="4 0 0" angularVelocity="0 40 0"
     inertia=".0001 0 0  0 .0001 0  0 0 .0001" forces=".16 0 0, -.08 0 0" torques="0 .01 0, 0 -.002 0"
     autoDamp="true" linearDampingFactor=".4" angularDampingFactor=".1"/>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto seed = s->scene().defs.at("Seed");
  auto check = [&](double t, double target) {
    s->tick(t);
    const double drift =
        sdk::readField<SFVec3f>(*seed, "linearVelocity").value().x;
    const double spin =
        sdk::readField<SFVec3f>(*seed, "angularVelocity").value().y;
    std::cout << t << " s, drift " << drift << " m/s, spin " << spin
              << " rad/s, net force " << rig->thrust << " N, torque "
              << rig->turn << " N m\n";
    return std::abs(drift - target) < 1e-5 &&
           std::abs(spin - 10 * target) < 1e-4;
  };
  // The caps remove just the initial momentum. Wind supplies the remainder.
  if (!check(.125, 1))
    return 1;
  if (s->context().postEvent(seed.get(), "set_autoDamp", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  return !check(.25, 2);
}
