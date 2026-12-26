// A potter turns a banding wheel by hand to paint one stripe around a cup.
// Measure how far the clay passes under a stationary brush between grips.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto studio = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Group>
      <CylinderSensor DEF="Grip" autoOffset="true"/>
      <Transform DEF="Wheel">
        <Shape><Cylinder radius=".15" height=".04"/></Shape>
        <Transform translation="0 .08 0">
          <Shape DEF="Cup"><Cylinder DEF="Clay" radius=".08" height=".12"/></Shape>
        </Transform>
      </Transform>
    </Group>
    <ROUTE fromNode="Grip" fromField="rotation_changed" toNode="Wheel" toField="set_rotation"/>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(studio, sdk::Encoding::XML), options);
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  const auto &grip = *defs.at("Grip");
  const auto radius = sdk::readField<float>(*defs.at("Clay"), "radius").value();
  session->tick(0);
  ctx.setPointerPresent(true);

  // Press from above on the exposed disk, 12 cm from the spindle.
  double now = 0;
  const auto hand = [&](float angle, bool down) {
    ctx.setPointer(
        {{.12f * std::sin(angle), 1, .12f * std::cos(angle)}, {0, -1, 0}});
    ctx.setPointerButton(down);
    now += .1;
    session->tick(now);
    if (sdk::readField<bool>(grip, "isActive").value() != down)
      throw std::runtime_error("wheel lost the grip");
  };

  constexpr double turn = 2 * std::numbers::pi;
  double swept = 0, previous = 0;
  const auto stroke = [&](int eighths, double expectedOffset) {
    hand(0, true);
    for (int i = 1; i <= eighths; ++i) {
      hand(float(i * turn / 8), true);
      const auto rim =
          ctx.worldOf(defs.at("Cup").get()).transformDirection({0, 0, 1});
      const double bearing = std::atan2(rim.x, rim.z);
      // The hand moves less than half a turn per tick. Resolve the wrap
      // before integrating brush travel, including across a release.
      const double step = std::remainder(bearing - previous, turn);
      if (!(std::abs(step - turn / 8) < 1e-5))
        throw std::runtime_error("cup slipped under the brush");
      swept += step;
      previous = bearing;
    }
    hand(float(eighths * turn / 8), false);
    const auto saved = sdk::readField<float>(grip, "offset").value();
    std::cout << "Release at " << saved * 360 / turn << " deg, " << swept / turn
              << " turns painted, " << 1000 * radius * swept << " mm\n";
    if (!(std::abs(saved - expectedOffset) < 1e-5))
      throw std::runtime_error("incorrect starting angle for next grip");
  };
  stroke(6, -turn / 4);
  stroke(2, 0);
  if (!(std::abs(1000 * radius * swept - 502.655) < .001))
    throw std::runtime_error("stripe does not cover the circumference");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Pottery wheel failed: " << error.what() << '\n';
  return 1;
}
