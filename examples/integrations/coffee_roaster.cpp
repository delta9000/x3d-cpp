// Replay a thermocouple glitch followed by a sustained temperature rise.
// Compare gauges fed every packet and only changes to the previous reading.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto gauges = R"(<X3D profile="Full" version="4.0"><Scene>
    <ScalarChaser DEF="Packets" initialValue="184" initialDestination="184" duration="4"/>
    <ScalarChaser DEF="Changes" initialValue="184" initialDestination="184" duration="4"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(gauges, sdk::Encoding::XML));
  const auto packets = session->scene().defs.at("Packets");
  const auto changes = session->scene().defs.at("Changes");
  auto send = [&](const auto &gauge, float degrees) {
    if (session->context().postEvent(gauge.get(), "set_destination", degrees) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("temperature update rejected");
  };

  // At one, two and three seconds a four-second half-cosine rise of 20 C
  // contributes 10 - 5*sqrt(2), 10 and 10 + 5*sqrt(2) degrees.
  const double quarter = 5 * std::sqrt(2.);
  const double expected[] = {
      184, 184,           194 - quarter, 194, 184 + 2 * quarter,
      194, 194 - quarter, 184,           184, 194 - quarter,
      194, 194 + quarter, 204,           204, 204};
  float last = 184, glitchPeak = 184;
  int crossing = -1, packetsIdle = -1, changesIdle = -1;
  std::cout << std::fixed << std::setprecision(3);
  for (int t = 0; t <= 14; ++t) {
    // A two-second 204 C pulse. The sustained reading at 8 s is repeated twice.
    if (t == 1 || t == 3 || (t >= 8 && t <= 10)) {
      const float degrees = t == 3 ? 184.f : 204.f;
      send(packets, degrees);
      if (degrees != last)
        send(changes, degrees);
      last = degrees;
    }
    session->tick(t);
    const auto dial = sdk::readField<float>(*changes, "value_changed").value();
    const auto other = sdk::readField<float>(*packets, "value_changed").value();
    const bool busy = sdk::readField<bool>(*packets, "isActive").value();
    const bool moving = sdk::readField<bool>(*changes, "isActive").value();
    if (!(std::abs(dial - expected[t]) < .0001 &&
          std::abs(other - dial) < .0001))
      throw std::runtime_error("gauge disagrees with reference trace");
    if (t < 8)
      glitchPeak = std::max(glitchPeak, dial);
    if (crossing < 0 && dial >= 200)
      crossing = t;
    if (t >= 8 && packetsIdle < 0 && !busy)
      packetsIdle = t;
    if (t >= 8 && changesIdle < 0 && !moving)
      changesIdle = t;
    std::cout << t << " s, probe " << last << " C, dial " << dial
              << " C, active (packets, changes) " << busy << ", " << moving
              << '\n';
  }
  std::cout << "Glitch peak " << glitchPeak << " C, first 200 C crossing at "
            << crossing << " s, repeats extended activity by "
            << packetsIdle - changesIdle << " s\n";
  if (!(glitchPeak < 200 && crossing == 11 && packetsIdle == 14 &&
        changesIdle == 12))
    throw std::runtime_error("unexpected threshold or idle time");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Roast gauge failed: " << error.what() << '\n';
  return 1;
}
