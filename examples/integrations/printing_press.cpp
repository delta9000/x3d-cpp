// Check impression depth and lateral registration independently on a synthetic
// replay of a platen press.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto press = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection gravity="0 0 0">
    <RigidBody DEF="Bed" containerField="bodies" fixed="true"/>
    <RigidBody DEF="Platen" containerField="bodies" position="0 .012 0"/>
    <SliderJoint DEF="Guide" containerField="joints" axis="0 -1 0"
        minSeparation="0" maxSeparation=".0114" sliderForce="300"
        forceOutput='"separation"'>
      <RigidBody USE="Bed" containerField="body1"/>
      <RigidBody USE="Platen" containerField="body2"/>
    </SliderJoint>
  </RigidBodyCollection>
</Scene></X3D>)";

struct PlatenReplay final : sdk::PhysicsBackend {
  SFVec3f bed{}, start{}, platen{};
  float load = 0;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool fixed, const SFVec3f &p, const SFRotation &,
                     const SFVec3f &, const SFVec3f &) override {
    if (fixed) {
      bed = p;
      return 1;
    }
    start = platen = p;
    return 2;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    if (d.kind != ConstraintDesc::Kind::Slider || d.anchor != start ||
        d.bodyA != 1 || d.bodyB != 2 || d.maxLimit != .0114f)
      throw std::runtime_error("wrong platen guide");
    return 1;
  }
  void getBodyTransform(WorldHandle, BodyHandle h, SFVec3f &p,
                        SFRotation &q) const override {
    p = h == 1 ? bed : platen;
    q = {0, 0, 1, 0};
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = w = {0, 0, 0};
  }
  void applyForce(WorldHandle, BodyHandle h, const SFVec3f &force,
                  const SFVec3f &) override {
    if (h == 2)
      load = -force.y;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double) override {}
};
} // namespace

int main() try {
  auto replay = std::make_shared<PlatenReplay>();
  sdk::SessionOptions options;
  options.physics.backend = replay;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(press, sdk::Encoding::XML), options);
  session->tick(0);
  const auto guide = session->scene().defs.at("Guide");
  const auto platen = session->scene().defs.at("Platen");
  const double open = replay->start.y - replay->bed.y;
  const auto proof = [&](double time, SFVec3f position, double depthMm,
                         double errorMm, bool expectedPass) {
    replay->platen = position;
    session->tick(time);
    const auto stroke = sdk::readField<float>(*guide, "separation").value();
    const auto face = sdk::readField<SFVec3f>(*platen, "position").value();
    // The two body origins are on the printing faces. Stock is 1 mm thick.
    const double depth = 1 - 1000 * (open - stroke);
    const double shift =
        1000 * std::hypot(face.x - replay->bed.x, face.z - replay->bed.z);
    const bool pass = std::abs(depth - .2) <= .05 && shift <= .15;
    std::cout << replay->load << " N, stroke " << 1000 * stroke
              << " mm, impression " << depth << " mm, register error " << shift
              << " mm, " << (pass ? "accept" : "reject") << '\n';
    if (!(replay->load == 300 && std::abs(depth - depthMm) < 1e-5 &&
          std::abs(shift - errorMm) < 1e-5 && pass == expectedPass))
      throw std::runtime_error("unexpected proof result");
  };
  proof(.1, {0, .0008f, 0}, .2, 0, true);
  proof(.2, {.0003f, .0008f, .0004f}, .2, .5, false);
  proof(.3, {0, .0006f, 0}, .4, 0, false);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Printing press failed: " << error.what() << '\n';
  return 1;
}
