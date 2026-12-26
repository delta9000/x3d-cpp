// Replay a wind-tunnel probe on a pitch/yaw gimbal. Estimate dynamic
// pressure from just the axial component of a 40 m/s stream along +Z.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
using namespace x3d::runtime;
constexpr auto tunnel = R"(<X3D profile="Full" version="4.0"><Scene>
  <RigidBodyCollection gravity="0 0 0">
    <RigidBody DEF="Probe" containerField="bodies"/>
    <DoubleAxisHingeJoint DEF="Gimbal" containerField="joints"
      axis1="1 0 0" axis2="0 1 0" minAngle1="-1.2" maxAngle1="1.2"
      desiredAngularVelocity1=".2" desiredAngularVelocity2=".1"
      maxTorque1="2" maxTorque2="3"
      forceOutput='"hinge1Angle" "hinge2Angle" "hinge1AngleRate" "hinge2AngleRate"'>
      <RigidBody USE="Probe" containerField="body1"/>
    </DoubleAxisHingeJoint>
  </RigidBodyCollection>
</Scene></X3D>)";

struct GimbalReplay final : sdk::PhysicsBackend {
  SFRotation pose{0, 1, 0, 0};
  SFVec3f omega{};
  ConstraintDesc drive;
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    return 1;
  }
  ConstraintHandle addConstraint(WorldHandle,
                                 const ConstraintDesc &d) override {
    drive = d;
    return 1;
  }
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p,
                        SFRotation &q) const override {
    p = {0, 0, 0};
    q = pose;
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &v,
                       SFVec3f &w) const override {
    v = {0, 0, 0};
    w = omega;
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void step(WorldHandle, double) override {}
};
} // namespace

int main() try {
  auto replay = std::make_shared<GimbalReplay>();
  sdk::SessionOptions options;
  options.physics.backend = replay;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(tunnel, sdk::Encoding::XML), options);
  session->tick(0);
  const auto gimbal = session->scene().defs.at("Gimbal");
  const auto &drive = replay->drive;
  if (drive.kind != ConstraintDesc::Kind::DoubleAxisHinge ||
      drive.axis.x != 1 || drive.axis2.y != 1 || drive.motor1MaxTorque != 2 ||
      drive.motor2MaxTorque != 3)
    throw std::runtime_error("incorrect gimbal mounting or torque limits");

  const auto read = [&](const char *field) {
    return sdk::readField<float>(*gimbal, field).value();
  };
  const auto sample = [&](double t, SFRotation pose, SFVec3f omega,
                          double pitch, double yaw, double expectedPa) {
    replay->pose = pose;
    replay->omega = omega;
    session->tick(t);
    const double a = read("hinge1Angle"), b = read("hinge2Angle");
    const double rate = read("hinge1AngleRate");
    const double axial = 40 * std::cos(a) * std::cos(b);
    const double pressure = .5 * 1.2 * axial * axial; // Air at 1.2 kg/m³.
    std::cout << "Pitch " << a << ", yaw " << b << " rad, world X rate "
              << omega.x << ", pitch rate " << rate << " rad/s, " << pressure
              << " Pa\n";
    if (!(std::abs(a - pitch) < 1e-6 && std::abs(b - yaw) < 1e-6 &&
          std::abs(rate - drive.motor1Velocity) < 1e-6 &&
          std::abs(read("hinge2AngleRate") - drive.motor2Velocity) < 1e-6 &&
          std::abs(pressure - expectedPa) < 1e-4))
      throw std::runtime_error("gimbal sweep missed calibration");
  };
  constexpr float pi = std::numbers::pi_v<float>;
  sample(.1, {0, 1, 0, 0}, {.2f, .1f, 0}, 0, 0, 960);
  // Yaw 60° followed by pitch 60° about the probe's local X.
  const float axis = 1 / std::sqrt(7.f);
  sample(.2,
         {std::sqrt(3.f) * axis, std::sqrt(3.f) * axis, -axis,
          2 * std::acos(.75f)},
         {.1f, .1f, -std::sqrt(3.f) * .1f}, pi / 3, pi / 3, 60);
  // Broadside, the pitch motor now turns entirely about world -Z.
  sample(.3, {0, 1, 0, pi / 2}, {0, .1f, -.2f}, 0, pi / 2, 0);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Wind tunnel failed: " << error.what() << '\n';
  return 1;
}
