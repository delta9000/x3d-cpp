// Synthetic bench gauge for a prosthetic ball and socket. The replay supplies
// measured centre offsets, including an interference fit. No contact solver.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto gauge = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection gravity="0 0 0">
    <RigidBody DEF="Ball" containerField="bodies" position=".04 0 0">
      <CollidableShape containerField="geometry">
        <Shape containerField="shape"><Sphere radius=".01425"/></Shape>
      </CollidableShape>
    </RigidBody>
    <BallJoint DEF="Socket" containerField="joints" anchorPoint=".04 0 0"
        forceOutput='"body1AnchorPoint" "body2AnchorPoint"'>
      <RigidBody USE="Ball" containerField="body1"/>
    </BallJoint>
  </RigidBodyCollection>
</Scene></X3D>)";

struct Probe final : sdk::PhysicsBackend {
  SFVec3f origin{}, offset{};
  float radius = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &shape,
                     const MassProperties &, bool, const SFVec3f &p,
                     const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    if (shape.kind != ShapeDesc::Kind::Sphere)
      throw std::runtime_error("missing spherical gauge surface");
    origin = p;
    radius = shape.sphereRadius;
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    if (d.kind != ConstraintDesc::Kind::Ball || d.anchor != origin)
      throw std::runtime_error("ball mounted off centre");
    return 1;
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &q) const override {
    p = {origin.x + offset.x, origin.y + offset.y, origin.z + offset.z};
    q = {0, 0, 1, 0};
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
  auto probe = std::make_shared<Probe>();
  sdk::SessionOptions options;
  options.physics.backend = probe;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(gauge, sdk::Encoding::XML), options);
  session->tick(0);
  const auto joint = session->scene().defs.at("Socket");
  const auto check = [&](double time, SFVec3f offset, double expectedMm) {
    probe->offset = offset;
    session->tick(time);
    const auto ball =
        sdk::readField<SFVec3f>(*joint, "body1AnchorPoint").value();
    const auto cup =
        sdk::readField<SFVec3f>(*joint, "body2AnchorPoint").value();
    // The ball's initial axes align with the world. Only its origin differs.
    const auto base = probe->origin;
    const double error =
        std::hypot(base.x + ball.x - cup.x, base.y + ball.y - cup.y,
                   base.z + ball.z - cup.z);
    constexpr double boreRadiusMm = 15;
    const double clearance = boreRadiusMm - 1000 * (probe->radius + error);
    std::cout << "Anchor x readings " << 1000 * ball.x << ", " << 1000 * cup.x
              << " mm, centre offset " << 1000 * error
              << " mm, radial clearance " << clearance << " mm\n";
    if (!(session->physics()->jointCount() == 1 && cup.x == .04f &&
          std::abs(clearance - expectedMm) < 1e-4))
      throw std::runtime_error("socket gauge mismatch");
  };
  check(.1, {}, .75);
  check(.2, {.0003f, 0, .0004f}, .25);
  check(.3, {.0006f, 0, .0008f}, -.25);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Socket replay failed: " << error.what() << '\n';
  return 1;
}
