// Time a turntable's lead-in under constant net torque. The platter supplier
// quotes inertia in g cm², but the motor catalogue quotes torque in cN cm.
#include "x3d/sdk.hpp"
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;
using namespace x3d::core;

int main() try {
  auto sheet = sdk::parseDocument(R"(<X3D profile="Full" version="4.0">
    <head>
      <unit category="length" name="centimetre" conversionFactor="0.01"/>
      <unit category="force" name="centinewton" conversionFactor="0.01"/>
      <unit category="mass" name="gram" conversionFactor="0.001"/>
    </head><Scene><RigidBodyCollection gravity="0 0 0">
      <RigidBody DEF="Platter" mass="2000" torques="0 600 0, 0 -100 0"
        inertia="50000 0 0  0 100000 0  0 0 50000"/>
    </RigidBodyCollection></Scene></X3D>)",
                                  sdk::Encoding::XML);
  const auto spinUp = [](const sdk::Scene &scene) {
    const auto &disc = *scene.defs.at("Platter");
    const auto inertia = sdk::readField<SFMatrix3f>(disc, "inertia").value();
    const auto torque = sdk::readField<MFVec3f>(disc, "torques").value();
    const double net = torque.at(0).y + torque.at(1).y;
    if (!(net > 0))
      throw std::runtime_error("drive cannot overcome drag");
    return (45 * 2 * std::numbers::pi / 60) * inertia.matrix[1][1] / net;
  };
  const double raw = spinUp(sheet.scene);
  auto live = sdk::RuntimeSession::create(std::move(sheet));
  const double seconds = spinUp(live->scene());
  const auto text = sdk::JsonWriter{}.writeDocument(live->document());
  auto copy = sdk::parseDocument(text, sdk::Encoding::JSON);
  const auto restored = spinUp(copy.scene);
  auto replay = sdk::RuntimeSession::create(std::move(copy));
  // A uniform 2 kg disc of radius 0.1 m driven at 0.05 N m.
  const double expected = 1.5 * std::numbers::pi * (0.5 * 2 * .1 * .1) / .05;
  std::cout << "45 rpm in " << seconds << " s, raw ratio overstates by "
            << raw / seconds << " times, JSON replay "
            << spinUp(replay->scene()) << " s\n";
  if (!(std::abs(seconds - expected) < 1e-6 &&
        std::abs(raw / seconds - 1000) < .001 &&
        std::abs(restored - raw) < .001 &&
        std::abs(spinUp(replay->scene()) - expected) < 1e-6))
    throw std::runtime_error("incorrect compound units");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
