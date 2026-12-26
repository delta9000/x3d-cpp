// Replay an eastbound equatorial pass at 500 km altitude. Both dishes sit
// at sea level on the WGS84 equator. Ignore refraction and terrain.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto pass = R"(<X3D profile="Full" version="4.0"><Scene>
    <GeoPositionInterpolator DEF="Endpoints" key="0 1"
        keyValue="0 140 500000  0 -140 500000"/>
    <GeoPositionInterpolator DEF="Track" key="0 .5 .5 1"
        keyValue="0 140 500000  0 180 500000  0 -180 500000  0 -140 500000"/>
    <Transform DEF="Relay"><Shape><Sphere radius="10000"/></Shape></Transform>
    <ROUTE fromNode="Track" fromField="value_changed" toNode="Relay" toField="set_translation"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(pass, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto sample = [&](const char *track, float fraction) {
    if (session->context().postEvent(defs.at(track).get(), "set_fraction",
                                     fraction) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("track sample rejected");
  };

  constexpr double rad = std::numbers::pi / 180;
  constexpr double earth = 6378137, orbit = earth + 500000;
  std::cout << std::fixed << std::setprecision(2);
  for (int step = 0; step <= 16; ++step) {
    sample("Track", step / 16.f);
    if (step == 8)
      sample("Endpoints", .5f);
    session->tick(80 * step);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing satellite");
    const auto &relay = session->extractor().item(frame.added.front());
    const auto p = relay.worldTransform.transformPoint({});
    const double phase = (140 + 5 * step) * rad;
    if (!(std::hypot(p.x - orbit * std::cos(phase),
                     p.y - orbit * std::sin(phase), p.z) < 1))
      throw std::runtime_error("relay departed the circular track");

    if (step == 8) {
      // With only two keys the longitude passes through Greenwich.
      const auto wrong = sdk::readField<x3d::core::SFVec3d>(
                             *defs.at("Endpoints"), "geovalue_changed")
                             .value();
      std::cout << "Two-key midpoint " << wrong.y << " deg, split track "
                << std::atan2(p.y, p.x) / rad << " deg\n";
      if (wrong.y != 0)
        throw std::runtime_error("unexpected endpoint interpolation");
    }

    // Resolve each sightline in the local vertical and tangent directions.
    const auto elevation = [&](double longitude) {
      const double x = std::cos(longitude * rad), y = std::sin(longitude * rad);
      return std::atan2(x * p.x + y * p.y - earth,
                        std::abs(x * p.y - y * p.x)) /
             rad;
    };
    const double a = elevation(165), b = elevation(-165);
    const bool first = a > 0, second = b > 0;
    const auto link = first && second ? "handoff"
                      : first         ? "165E"
                      : second        ? "165W"
                                      : "blackout";
    std::cout << step * 80 << " s, elevation " << a << " / " << b << " deg, "
              << link << '\n';
    // Horizon half-angle acos(earth/orbit) is between 20 and 25 degrees.
    if (first != (step >= 1 && step <= 9) ||
        second != (step >= 7 && step <= 15) || (step == 5 && !(a > 89.99)) ||
        (step == 11 && !(b > 89.99)))
      throw std::runtime_error("unexpected contact window");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Orbital handoff failed: " << e.what() << '\n';
  return 1;
}
