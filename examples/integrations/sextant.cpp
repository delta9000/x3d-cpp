// Sight the top of a lighthouse 30 m above eye level with a simulated
// sextant. The index mirror turns through half the observed elevation.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // The encoder counts clockwise. Its 345 degrees about -Z describes
  // a counterclockwise tilt of 15 degrees above the horizontal.
  constexpr auto instrument = R"(<X3D profile="Full" version="4.0"><Scene>
    <OrientationDamper DEF="Index" order="1" tau=".25" tolerance=".0001"
        initialValue="0 0 1 0" initialDestination="0 0 -1 6.021385919"/>
    <Transform DEF="Mirror">
      <Shape><Box size=".04 .001 .02"/></Shape>
    </Transform>
    <ROUTE fromNode="Index" fromField="value_changed" toNode="Mirror" toField="set_rotation"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(instrument, sdk::Encoding::XML));
  const auto index = session->scene().defs.at("Index");
  const auto mirror = session->scene().defs.at("Mirror");
  constexpr double degree = std::numbers::pi / 180;
  constexpr double height = 30;
  const double surveyed = height * std::sqrt(3.);
  int firstFix = -1;
  double previous = 0;
  std::cout << std::fixed << std::setprecision(4);
  for (int sample = 0; sample <= 10; ++sample) {
    const double seconds = sample * .25;
    session->tick(seconds);
    const auto world = session->context().worldTransform(mirror.get());
    const auto edge = world.transformDirection({1, 0, 0});
    const double elevation = 2 * std::atan2(edge.y, edge.x);
    const auto rotation =
        sdk::readField<x3d::core::SFRotation>(*index, "value_changed").value();
    const bool moving = sdk::readField<bool>(*index, "isActive").value();

    // One time constant per sample leaves 1/e of the angular error.
    // At sample eight the remaining mirror error is below 0.0001 rad.
    const double expected =
        30 * degree * (1 - (sample < 9 ? std::exp(-sample) : 0));
    if (!(std::abs(elevation - expected) < 1e-6 &&
          elevation >= previous - 1e-6) ||
        moving != (sample < 9))
      throw std::runtime_error("unexpected index mirror trajectory");
    previous = elevation;
    if (sample == 0) {
      std::cout << "Horizontal sight, no finite range\n";
      continue;
    }
    const double range = height / std::tan(elevation);
    const double arcmin = (30 - elevation / degree) * 60;
    if (firstFix < 0 && std::abs(arcmin) <= 1)
      firstFix = sample;
    if (!(std::isfinite(range) && range > 0 &&
          (moving || std::abs(range - surveyed) < .001)))
      throw std::runtime_error("range check failed");
    if (sample == 1 || sample >= 7)
      std::cout << seconds << " s, axis Z " << rotation.z << ", angle "
                << rotation.angle / degree << " deg, elevation "
                << elevation / degree << " deg, error " << arcmin
                << " arcmin, range " << range << " m\n";
  }
  if (firstFix != 8)
    throw std::runtime_error("wrong time to one arcminute");
  std::cout << "First sight within one arcminute at " << firstFix * .25
            << " s\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Sextant sight failed: " << error.what() << '\n';
  return 1;
}
