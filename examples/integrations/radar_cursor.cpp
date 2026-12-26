// A weather radar viewer moves its cursor between two rain echoes on
// the 100 km ring. Compare two ways to smooth a bearing across north.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto display = R"(<X3D profile="Full" version="4.0"><Scene>
    <ScalarDamper DEF="Raw" order="1" tau=".25" tolerance=".1"
                  initialValue="358" initialDestination="358"/>
    <ScalarDamper DEF="Continuous" order="1" tau=".25" tolerance=".1"
                  initialValue="358" initialDestination="358"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(display, sdk::Encoding::XML));
  const auto raw = session->scene().defs.at("Raw");
  const auto continuous = session->scene().defs.at("Continuous");
  session->tick(0);

  constexpr float from = 358, to = 2;
  const auto aim = [&](const auto &cursor, float bearing) {
    if (session->context().postEvent(cursor.get(), "set_destination",
                                     bearing) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("bearing update rejected");
  };
  aim(raw, to);
  // Keep a continuous angle through the filter. Wrap for display only.
  aim(continuous, from + std::remainder(to - from, 360.f));
  const auto bearing = [](const auto &cursor) {
    return std::fmod(sdk::readField<float>(*cursor, "value_changed").value(),
                     360.);
  };
  const auto active = [](const auto &cursor) {
    return sdk::readField<bool>(*cursor, "isActive").value();
  };
  session->tick(1);
  if (bearing(raw) != from || bearing(continuous) != from || !active(raw) ||
      !active(continuous))
    throw std::runtime_error("cursor jumped on receipt of the bearing");

  // Half of the initial error remains after tau * ln(2). The short
  // arc passes through north and the long arc through south.
  session->tick(1 + .25 * std::numbers::ln2);
  const double a = bearing(raw), b = bearing(continuous);
  const double separation =
      200 * std::abs(std::sin((a - b) * std::numbers::pi / 360));
  std::cout << std::fixed << std::setprecision(3) << "Halfway, raw " << a
            << " deg, continuous " << b << " deg, " << separation
            << " km apart\n";
  if (!(std::abs(a - 180) < .001 && std::abs(b) < .001 &&
        std::abs(separation - 200) < .001))
    throw std::runtime_error("unexpected crossing on the range ring");

  // At four time constants the short arc is inside the angular tolerance.
  // The next display tick tests that error and snaps to the destination.
  session->tick(2);
  const double error = to - bearing(continuous);
  const double offset = 200000 * std::sin(error * std::numbers::pi / 360);
  if (!(std::abs(error - 4 * std::exp(-4.)) < .0001 && error < .1 &&
        active(continuous)))
    throw std::runtime_error("unexpected residual bearing error");
  session->tick(2.25);
  if (bearing(continuous) != to || active(continuous) || !active(raw))
    throw std::runtime_error("wrong cursor settled first");
  std::cout << "At 1 s, short arc still " << offset
            << " m from the echo, locked at 1.25 s\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Radar cursor failed: " << e.what() << '\n';
  return 1;
}
