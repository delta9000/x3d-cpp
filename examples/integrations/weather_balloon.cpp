// Identify a temperature inversion during a synthetic balloon ascent.
// Height above launch drives both instruments. Only GPS lasts to 2 km.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Keys are fractions of 2000 m. Drift is east and north in metres.
  constexpr auto sounding = R"(<X3D profile="Full" version="4.0"><Scene>
    <PositionInterpolator2D DEF="Drift" key="0 .75 1"
        keyValue="0 0   900 1200   1800 1000"/>
    <ScalarInterpolator DEF="Celsius" key="0 .375 .5 .75"
        keyValue="18 12 15 11"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(sounding, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto drift = defs.at("Drift"), thermometer = defs.at("Celsius");
  const auto keys =
      sdk::readField<x3d::core::MFFloat>(*thermometer, "key").value();
  if (keys.empty())
    throw std::runtime_error("no temperature record");

  constexpr int step = 250;
  std::optional<float> previous;
  int inversions = 0, missing = 0;
  for (int height = 0; height <= 2000; height += step) {
    const float fraction = height / 2000.f;
    for (const auto &sensor : {drift, thermometer})
      if (session->context().postEvent(sensor.get(), "set_fraction",
                                       fraction) != sdk::FieldWriteResult::Ok)
        throw std::runtime_error("sounding query rejected");
    session->tick(height / 5.0); // Constant 5 m/s ascent.
    const auto p =
        sdk::readField<x3d::core::SFVec2f>(*drift, "value_changed").value();
    const auto c = sdk::readField<float>(*thermometer, "value_changed").value();
    const auto distance = std::hypot(p.x, p.y);
    std::cout << height << " m above launch, drift " << distance << " m";
    if (height == 2000 && (p.x != 1800 || p.y != 1000))
      throw std::runtime_error("missing final GPS fix");

    // Interpolators hold their endpoint values outside the key interval.
    // Discard these before differencing or we invent an isothermal layer.
    if (fraction < keys.front() || fraction > keys.back()) {
      std::cout << ", temperature missing (held " << c << " C)\n";
      if (height <= 1500 || c != 11)
        throw std::runtime_error("unexpected thermometer cutoff");
      previous.reset();
      ++missing;
      continue;
    }

    std::cout << ", " << c << " C";
    if (previous) {
      const double lapse = (*previous - c) * 1000.0 / step;
      std::cout << ", lapse rate " << lapse << " C/km";
      if (lapse != (height == 1000 ? -12 : 8))
        throw std::runtime_error("wrong layer temperature gradient");
      if (lapse < 0) {
        ++inversions;
        std::cout << ", inversion from " << height - step << " to " << height
                  << " m";
        if (c != 15 || !(std::abs(distance - 1000) < 0.001))
          throw std::runtime_error("incorrect inversion top");
      }
    }
    previous = c;
    std::cout << '\n';
  }
  if (inversions != 1 || missing != 2)
    throw std::runtime_error("unexpected inversion or coverage count");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Weather balloon failed: " << e.what() << '\n';
  return 1;
}
