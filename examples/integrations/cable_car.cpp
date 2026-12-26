// Compare two ways of smoothing sparse cable-car positions for a route map.
// At a support the grade changes sign. How far below the cable does the
// displayed attachment point travel?
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Two straight spans, each 15 m in plan with a 5 m change of height.
  // At 1 s the chaser is halfway to the support. Set tau to 1/ln(2)
  // so the damper has the same progress at this instant.
  constexpr auto map = R"(<X3D profile="Full" version="4.0"><Scene>
    <PositionChaser DEF="Chase" duration="2"
        initialValue="0 0 0" initialDestination="12 5 9"/>
    <PositionDamper DEF="Damp" order="1" tau="1.442695041" tolerance=".01"
        initialValue="0 0 0" initialDestination="12 5 9"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(map, sdk::Encoding::XML));
  const auto chase = session->scene().defs.at("Chase");
  const auto damp = session->scene().defs.at("Damp");
  using Point = x3d::core::SFVec3f;
  const Point station{24, 0, 18};
  struct Marker {
    double along, below;
    bool active;
  };
  auto marker = [](const auto &node) {
    const auto p = sdk::readField<Point>(*node, "value_changed").value();
    const double along = (4. * p.x + 3. * p.z) / 5;
    const double across = (3. * p.x - 4. * p.z) / 5;
    if (!(std::abs(across) < 1e-5 && along >= 0 && along <= 30))
      throw std::runtime_error("marker left the route in plan");
    const double cable = 5 - std::abs(15 - along) / 3;
    const double drop = cable - p.y;
    return Marker{along, std::abs(drop) < 1e-5 ? 0 : drop,
                  sdk::readField<bool>(*node, "isActive").value()};
  };

  double worstChase = 0, worstDamp = 0;
  std::cout << std::fixed << std::setprecision(3);
  for (int frame = 0; frame <= 28; ++frame) {
    const double t = frame * .5;
    // Receive the far station fix while both markers still climb.
    if (frame == 2) {
      for (const auto &node : {chase, damp})
        if (session->context().postEvent(node.get(), "set_destination",
                                         station) != sdk::FieldWriteResult::Ok)
          throw std::runtime_error("station fix rejected");
    }
    session->tick(t);
    const auto c = marker(chase);
    const auto d = marker(damp);
    if (!(c.below >= -1e-5 && d.below >= -1e-5) || c.active != (t < 3))
      throw std::runtime_error("unexpected height or chase time");
    if (t == 1 && !(std::abs(c.along - 7.5) < 1e-5 &&
                    std::abs(d.along - 7.5) < 1e-5 && d.active))
      throw std::runtime_error("markers did not start the second fix together");
    if (t == 3 &&
        !(c.along == 30 && d.active && std::abs(d.along - 24.375) < 1e-5))
      throw std::runtime_error("unexpected station approach");
    if (t == 14 && (c.along != 30 || d.along != 30 || d.active ||
                    c.below != 0 || d.below != 0))
      throw std::runtime_error("markers did not settle at station");
    worstChase = std::max(worstChase, c.below);
    worstDamp = std::max(worstDamp, d.below);
    if (t <= 3 || t == 14)
      std::cout << t << " s, chaser " << c.along << " m along, " << c.below
                << " m below, damper " << d.along << " m along, " << d.below
                << " m below\n";
  }
  // At 1.5 s the second fix contributes (1-cos(pi/4))/2 to the
  // chaser and 1-sqrt(1/2) to the damper. Extrapolating the first grade to the
  // far station puts the cable 10 m above the station.
  const double drop = 5 * (1 - std::sqrt(.5));
  if (!(std::abs(worstChase - drop) < 1e-5 &&
        std::abs(worstDamp - 2 * drop) < 1e-5))
    throw std::runtime_error("wrong peak drop at the support");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Cable car map failed: " << error.what() << '\n';
  return 1;
}
