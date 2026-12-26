// Estimate displaced flow from a wave tank piston. Its fixed body is driven
// kinematically by a stroke curve, including a delayed host frame.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Flume final : sdk::PhysicsBackend {
  double x = 0, v = 0, rate = 0, area = 0, strokeTime = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &shape,
                     const MassProperties &, bool fixed, const SFVec3f &p,
                     const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    x = p.x;
    area = 4 * shape.boxHalfExtents.y * shape.boxHalfExtents.z;
    return fixed ? 1 : 0;
  }
  void setKinematicTarget(WorldHandle, BodyHandle, const SFVec3f &p,
                          const SFRotation &, double dt) override {
    strokeTime = dt;
    v = (p.x - x) / dt;
  }
  void setBodyVelocity(WorldHandle, BodyHandle, const SFVec3f &speed,
                       const SFVec3f &) override {
    v = speed.x;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &speed,
                       SFVec3f &w) const override {
    speed = {static_cast<float>(v), 0, 0};
    w = {};
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &r) const override {
    p = {static_cast<float>(x), 0, 0};
    r = {0, 1, 0, 0};
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override {
    return 0;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void step(WorldHandle, double dt) override {
    x += v * dt;
    rate = 1000 * area * v;
  }
};

int main() {
  auto tank = std::make_shared<Flume>();
  sdk::SessionOptions options;
  options.physics.backend = tank;
  options.physics.fixedStep = .025;
  options.physics.maxSubsteps = 3;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection>
  <RigidBody DEF="Paddle" containerField="bodies" fixed="true">
   <CollidableShape containerField="geometry"><Shape containerField="shape"><Box size=".02 .5 .8"/></Shape></CollidableShape>
  </RigidBody>
 </RigidBodyCollection>
 <PositionInterpolator DEF="Stroke" key="0 .5 1" keyValue="0 0 0, .05 0 0, .2 0 0"/>
 <ROUTE fromNode="Stroke" fromField="value_changed" toNode="Paddle" toField="set_position"/>
 </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  auto pulse = [&](double t, float fraction, int steps, double expected) {
    if (s->context().postEvent(s->scene().defs.at("Stroke").get(),
                               "set_fraction",
                               fraction) != sdk::FieldWriteResult::Ok)
      return false;
    s->tick(t);
    std::cout << "Piston " << tank->x << " m, travel time " << tank->strokeTime
              << " s, displaced " << tank->rate << " L/s\n";
    return s->physics()->lastSubstepCount() == steps &&
           std::abs(tank->rate - expected) < .001 && tank->v == 0;
  };
  if (!pulse(.05, .5f, 2, 400) || !pulse(.55, 1.f, 3, 800))
    return 1;
  // Missed steps are discarded. There is no trailing flow.
  s->tick(.575);
  return !(s->physics()->lastSubstepCount() == 1 && tank->rate == 0 &&
           std::abs(tank->x - .2) < 1e-6);
}
