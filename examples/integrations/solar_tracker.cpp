// Close one control loop around each synthetic encoder reading. The motor
// drives a single-axis solar array. The backend records its commanded torque.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using namespace x3d::runtime;
constexpr auto arrayScene = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection gravity="0 0 0">
    <RigidBody DEF="Panel" containerField="bodies"/>
    <MotorJoint DEF="Drive" containerField="joints" autoCalc="true"
      motor1Axis="0 1 0" enabledAxes="1" forceOutput='"motor1Angle"'>
      <RigidBody USE="Panel" containerField="body1"/>
    </MotorJoint>
  </RigidBodyCollection>
</Scene></X3D>)";

struct Tracker final : sdk::PhysicsBackend {
  float angle = 0;
  SFVec3f torque{};
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override {
    throw std::runtime_error("unexpected mechanical constraint");
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &q) const override {
    p = {0, 0, 0};
    q = {0, 1, 0, angle};
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = w = {0, 0, 0};
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &t) override {
    torque = t;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double) override {}
};
} // namespace

int main() try {
  auto tracker = std::make_shared<Tracker>();
  sdk::SessionOptions options;
  options.physics.backend = tracker;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(arrayScene, sdk::Encoding::XML), options);
  session->tick(0);
  if (session->physics()->jointCount() != 1)
    throw std::runtime_error("drive is disconnected");
  const auto drive = session->scene().defs.at("Drive");
  constexpr double degree = std::numbers::pi / 180;
  double time = 0;
  const auto track = [&](double shaft, double sun, double expectedBearing,
                         double expectedTorque, double expectedPower) {
    tracker->angle = static_cast<float>(shaft * degree);
    session->tick(time += .1);
    const double bearing =
        sdk::readField<float>(*drive, "motor1Angle").value() / degree;
    const double error = std::remainder(sun - bearing, 360.0);
    // 0.1 N m per degree, with a deadband and a 3 N m drive limit.
    const float command =
        std::abs(error) < .01
            ? 0.f
            : static_cast<float>(std::clamp(.1 * error, -3., 3.));
    if (session->context().postEvent(drive.get(), "set_axis1Torque", command) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("motor torque rejected");
    tracker->torque = {0, 0, 0};
    session->tick(time += .1);
    // Ideal 400 W front face with sunlight in the plane of rotation.
    const double power = 400 * std::max(0., std::cos(error * degree));
    const auto t = tracker->torque;
    std::cout << "Shaft " << shaft << ", bearing " << bearing << ", sun " << sun
              << ", error " << error << " deg, " << t.y << " N m, " << power
              << " W\n";
    if (!(std::abs(bearing - expectedBearing) < 1e-4 &&
          std::abs(t.y - expectedTorque) < 1e-5 && t.x == 0 && t.z == 0 &&
          std::abs(power - expectedPower) < .01))
      throw std::runtime_error("incorrect tracking correction or power");
  };
  track(0, 120, 0, 3, 0); // Sun behind the array.
  track(170, -170, 170, 2, 375.88);
  track(190, 170, -170, -2, 375.88);
  track(0, 0, 0, 0, 400);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Solar tracker failed: " << error.what() << '\n';
  return 1;
}
