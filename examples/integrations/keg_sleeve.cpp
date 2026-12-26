// Does a cylindrical mini-keg pass through the circular sleeve of a washer?
// Compare its collision geometry with the box used in a coarse preview.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using namespace x3d::runtime;

struct Gauge final : sdk::PhysicsBackend {
  ShapeDesc keg;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &shape,
                     const MassProperties &, bool, const SFVec3f &,
                     const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    keg = shape;
    return 1;
  }
  bool setBodyShape(WorldHandle, BodyHandle, const ShapeDesc &shape) override {
    keg = shape;
    return true;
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
  auto gauge = std::make_shared<Gauge>();
  sdk::SessionOptions options;
  options.physics.backend = gauge;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
 <RigidBodyCollection gravity="0 0 0">
  <RigidBody containerField="bodies">
   <CollidableOffset DEF="Jig" containerField="geometry" translation=".2 0 0" rotation="0 1 0 1.57079633" enabled="true">
    <CollidableShape containerField="collidable" translation="0 0 .1" rotation="0 1 0 .78539816" visible="false">
     <Shape containerField="shape"><Cylinder height=".34" radius=".1"/></Shape>
    </CollidableShape>
   </CollidableOffset>
  </RigidBody>
  <CollisionCollection containerField="collider" enabled="true">
   <CollisionSpace DEF="Bay" containerField="collidables" useGeometry="false" enabled="true">
    <CollidableOffset USE="Jig" containerField="collidables"/>
   </CollisionSpace>
  </CollisionCollection>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  s->tick(0);
  const auto bay = s->scene().defs.at("Bay");
  auto measure = [&](double t, double wanted) {
    s->tick(t);
    const auto &part = gauge->keg.parts.at(0);
    const auto &k = part.shape;
    const auto half = k.boxHalfExtents;
    const double radius = k.kind == ShapeDesc::Kind::Box
                              ? std::hypot(half.x, half.z)
                              : k.cylinderRadius;
    const double gap =
        1000 * (.12 - radius -
                std::hypot(part.translation.x - .3, part.translation.z));
    std::cout << "Keg centre " << part.translation.x << " m, radial clearance "
              << gap << " mm\n";
    return gauge->keg.collides && std::abs(gap - wanted) < .001;
  };
  if (!measure(.1, -21.42136))
    return 1;
  if (s->context().postEvent(bay.get(), "set_useGeometry", true) !=
          sdk::FieldWriteResult::Ok ||
      !measure(.2, 20))
    return 1;
  if (s->context().postEvent(bay.get(), "set_enabled", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(.3);
  std::cout << "Bay disabled, colliding " << gauge->keg.collides << ", bodies "
            << s->physics()->bodyCount() << '\n';
  return gauge->keg.collides || s->physics()->bodyCount() != 1;
}
