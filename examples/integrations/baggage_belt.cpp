// Size a baggage conveyor from the collision shapes and surface speeds that
// the SDK actually sends to a physics backend. Assume no slip on a level belt.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto conveyor = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection>
    <RigidBody fixed="true" position="0 -.1 0" containerField="bodies">
      <CollidableShape DEF="Deck" containerField="geometry">
        <Shape containerField="shape"><Box size="6.8 .2 1.2"/></Shape>
      </CollidableShape>
    </RigidBody>
    <RigidBody position="-3 .15 .05" mass="18" containerField="bodies">
      <CollidableShape DEF="Case" containerField="geometry">
        <Shape containerField="shape"><Box size=".8 .3 .8"/></Shape>
      </CollidableShape>
    </RigidBody>
    <CollisionCollection DEF="Drive" containerField="collider"
      surfaceSpeed="1.5 .1" appliedParameters='"SPEED-1"'>
      <CollidableShape USE="Deck" containerField="collidables"/>
      <CollidableShape USE="Case" containerField="collidables"/>
    </CollisionCollection>
  </RigidBodyCollection>
</Scene></X3D>)";

struct Box {
  SFVec3f center, half;
};

// Record the contact settings while keeping the two boxes at their infeed
// poses.
struct Survey final : sdk::PhysicsBackend {
  std::array<Box, 2> boxes{};
  ContactSurface surface;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &shape,
                     const MassProperties &, bool fixed, const SFVec3f &p,
                     const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    if (shape.kind != ShapeDesc::Kind::Box || !shape.collides)
      throw std::runtime_error("expected a colliding box");
    const unsigned index = fixed ? 0 : 1;
    boxes[index] = {p, shape.boxHalfExtents};
    return index + 1;
  }
  void setContactSurface(WorldHandle, const ContactSurface &s) override {
    surface = s;
  }
  void getBodyTransform(WorldHandle, BodyHandle h, SFVec3f &p,
                        SFRotation &q) const override {
    p = boxes.at(h - 1).center;
    q = {0, 0, 1, 0};
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = w = {0, 0, 0};
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override {
    return 0;
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double) override {}
};
} // namespace

int main() try {
  auto survey = std::make_shared<Survey>();
  sdk::SessionOptions options;
  options.physics.backend = survey;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(conveyor, sdk::Encoding::XML), options);
  session->tick(0);
  const auto check = [&](double time, double expected) {
    session->tick(time);
    const auto &[deck, bag] = survey->boxes;
    const auto speed = survey->surface.speed;
    const double gap = bag.center.y - bag.half.y - deck.center.y - deck.half.y;
    if (!(std::abs(gap) < 1e-6 && speed.x > 0 &&
          session->physics()->bodyCount() == 2))
      throw std::runtime_error("missing support or drive");
    // Project to the instant the leading edge reaches the discharge roller.
    const double travel =
        (deck.center.x + deck.half.x - bag.center.x - bag.half.x) / speed.x;
    const double offset = bag.center.z - deck.center.z + speed.y * travel;
    const double margin = deck.half.z - bag.half.z - std::abs(offset);
    std::cout << "Surface " << speed.x << ", " << speed.y << " m/s, " << travel
              << " s to discharge, side clearance " << 1000 * margin << " mm\n";
    if (!(std::abs(travel - 4) < 1e-5 && std::abs(margin - expected) < 1e-5))
      throw std::runtime_error("unexpected conveyor clearance");
  };
  check(.1, .15);
  auto drive = session->scene().defs.at("Drive");
  if (session->context().postEvent(drive.get(), "set_appliedParameters",
                                   x3d::core::MFString{"SPEED-1", "SPEED-2"}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("cross feed rejected");
  check(.2, -.25);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Baggage belt failed: " << error.what() << '\n';
  return 1;
}
