// Replay synthetic heel and toe contacts for a gymnastics landing mat.
// Use a reference Contact as a penetration limit for this drill.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto gym = R"(<X3D profile="Full" version="4.0"><Scene>
  <Script>
    <field name="reference" type="SFNode" accessType="initializeOnly">
      <Contact DEF="Limit" depth=".06"/>
    </field>
  </Script>
  <RigidBodyCollection>
    <RigidBody containerField="bodies" fixed="true">
      <CollidableOffset DEF="Base" containerField="geometry" translation="0 .1 0">
        <CollidableShape DEF="Foam" containerField="collidable">
          <Shape containerField="shape"><Box size="4 .2 3"/></Shape>
        </CollidableShape>
      </CollidableOffset>
    </RigidBody>
    <RigidBody containerField="bodies" position="0 .25 0">
      <CollidableShape DEF="Shoe" containerField="geometry">
        <Shape containerField="shape"><Box size=".12 .1 .3"/></Shape>
      </CollidableShape>
    </RigidBody>
    <CollisionCollection DEF="Landing" containerField="collider">
      <CollisionSpace containerField="collidables" useGeometry="true">
        <CollidableOffset USE="Base" containerField="collidables"/>
        <CollidableShape USE="Shoe" containerField="collidables"/>
      </CollisionSpace>
    </CollisionCollection>
  </RigidBodyCollection>
  <CollisionSensor DEF="Pad">
    <CollisionCollection USE="Landing" containerField="collider"/>
  </CollisionSensor>
</Scene></X3D>)";

struct LandingReplay final : sdk::PhysicsBackend {
  float top = 0, heel = 0, toe = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &s, const MassProperties &,
                     bool fixed, const SFVec3f &p, const SFRotation &,
                     const SFVec3f &, const SFVec3f &) override {
    if (!fixed)
      return 2;
    const auto &foam = s.parts.at(0);
    top = p.y + foam.translation.y + foam.shape.boxHalfExtents.y;
    return 1;
  }
  void drainContacts(WorldHandle, std::vector<ContactPoint> &out) override {
    if (heel > 0)
      out.push_back({1, 2, 0, 0, {0, top, -.1f}, {0, 1, 0}, heel});
    if (toe > 0)
      out.push_back({1, 2, 0, 0, {0, top, .1f}, {0, 1, 0}, toe});
  }
  void getBodyTransform(WorldHandle, BodyHandle h, SFVec3f &p,
                        SFRotation &q) const override {
    p = {0, h == 1 ? 0.f : top + .05f - (heel + toe) / 2, 0};
    q = {1, 0, 0, h == 1 ? 0.f : std::atan((toe - heel) / .2f)};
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
  auto replay = std::make_shared<LandingReplay>();
  sdk::SessionOptions options;
  options.physics.backend = replay;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(gym, sdk::Encoding::XML), options);
  session->tick(0);
  const auto &defs = session->scene().defs;
  const auto pad = defs.at("Pad");
  const auto limit = sdk::readField<float>(*defs.at("Limit"), "depth").value();
  const auto active = [&] {
    return sdk::readField<bool>(*pad, "isActive").value();
  };
  const auto contacts = [&] {
    return sdk::readField<x3d::core::MFNode>(*pad, "contacts").value();
  };
  const auto impact = [&](double t, float heel, float toe,
                          float expectedMargin) {
    replay->heel = heel;
    replay->toe = toe;
    session->tick(t);
    const auto hits = contacts();
    if (!active() || hits.size() != 1)
      throw std::runtime_error("expected one shoe/mat pair");
    const auto &hit = *hits.at(0);
    const auto at = sdk::readField<SFVec3f>(hit, "position").value();
    const auto depth = sdk::readField<float>(hit, "depth").value();
    const auto margin = limit - depth;
    std::cout << (at.z < 0 ? "Heel" : "Toe") << " depth " << 1000 * depth
              << " mm, margin " << 1000 * margin << " mm\n";
    if (!(sdk::readField<x3d::core::SFNode>(hit, "geometry1").value() ==
              defs.at("Foam") &&
          sdk::readField<x3d::core::SFNode>(hit, "geometry2").value() ==
              defs.at("Shoe") &&
          at.y == .2f && at.z == (heel > toe ? -.1f : .1f) &&
          std::abs(margin - expectedMargin) < 1e-6))
      throw std::runtime_error("wrong surface or peak penetration");
  };
  impact(.1, .045f, .030f, .015f);
  impact(.2, .048f, .068f, -.008f);
  replay->heel = replay->toe = 0;
  session->tick(.3);
  if (active() || contacts().size() != 1)
    throw std::runtime_error("unexpected contact state after lift-off");
  std::cout << "Lift-off, sensor inactive, one stored contact\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Landing test failed: " << error.what() << '\n';
  return 1;
}
