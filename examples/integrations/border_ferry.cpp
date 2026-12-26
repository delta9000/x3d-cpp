// Time a synthetic ferry's stay inside a 60 m inspection berth that spans
// the date line. The receiver supplies ten-second fixes relative to the pier.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto terminal = R"(<X3D profile="Full" version="4.0"><Scene>
    <Viewpoint position="-45 0 0"/>
    <NavigationInfo type='"NONE"'/>
    <GeoProximitySensor DEF="Customs" center="-17 179.9999 4" size="60 6 12">
      <GeoOrigin containerField="geoOrigin" geoCoords="-17 179.9999 4" rotateYUp="true"/>
    </GeoProximitySensor>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(terminal, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &berth = *session->scene().defs.at("Customs");

  // WGS84 radius of this parallel at antenna height. Short east/west
  // offsets can be checked against arc length to the nearest centimetre.
  constexpr double rad = std::numbers::pi / 180;
  const double sinLat = std::sin(-17 * rad);
  const double radius =
      (6378137 / std::sqrt(1 - 0.00669438 * sinLat * sinLat) + 4) *
      std::cos(-17 * rad);
  struct Fix {
    double seconds;
    float east;
    bool inside;
  };
  constexpr Fix route[]{{0, -45, false}, {10, -15, true}, {20, 0, true},
                        {30, 0, true},   {40, 15, true},  {50, 45, false}};
  std::cout << std::fixed << std::setprecision(7);
  bool previouslyInside = false;
  for (const auto &fix : route) {
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation({fix.east, 0, 0})))
      throw std::runtime_error("receiver pose rejected");
    session->tick(fix.seconds);
    const bool inside = sdk::readField<bool>(berth, "isActive").value();
    if (inside != fix.inside)
      throw std::runtime_error("incorrect berth occupancy");

    // On exit the coordinates describe this fix, even though the event
    // time lies between this fix and the preceding one.
    if (inside || previouslyInside) {
      const auto geo =
          sdk::readField<x3d::core::SFVec3d>(berth, "geoCoord_changed").value();
      const double east = radius * rad * std::remainder(geo.y - 179.9999, 360.);
      std::cout << fix.seconds << " s, longitude " << geo.y << " deg, east "
                << east << " m" << (inside ? " inside" : " departed") << '\n';
      if (!(std::abs(geo.x + 17) < 1e-7 && std::abs(geo.z - 4) < .001 &&
            std::abs(east - fix.east) < .01 && (geo.y < 0) == (fix.east > 0)))
        throw std::runtime_error("bad geographic fix at the date line");
    }
    previouslyInside = inside;
  }

  // Both outer legs run at 3 m/s. The antenna crosses each face halfway
  // through a ten-second interval. The pause at the pier counts as dwell.
  const double entry = sdk::readField<double>(berth, "enterTime").value();
  const double exit = sdk::readField<double>(berth, "exitTime").value();
  const double dwell = exit - entry;
  if (!(std::abs(entry - 5) < .001 && std::abs(exit - 45) < .001))
    throw std::runtime_error("crossing times disagree with approach speed");
  std::cout << std::setprecision(2) << "Entry " << entry << " s, departure "
            << exit << " s, dwell " << dwell << " s, mean speed " << 60 / dwell
            << " m/s\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Ferry replay failed: " << e.what() << '\n';
  return 1;
}
