// Compare a synthetic port's UTM buoy chart with two vessel tracks. Estimate
// lateral clearance at the gate for a north-facing ferry drifting east.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// The chart lists northing first. The receiver sends easting first. Both
// use the southern hemisphere and a shared datum on the central meridian.
constexpr auto chart = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape><IndexedLineSet coordIndex="0 1 -1">
    <GeoCoordinate containerField="coord" geoSystem='"UTM" "Z33" "S"'
                   point="6400100 499984 0   6400100 500016 0">
      <GeoOrigin DEF="Pier" containerField="geoOrigin" rotateYUp="true"
                 geoSystem='"UTM" "Z33" "S"' geoCoords="6400000 500000 0"/>
    </GeoCoordinate>
  </IndexedLineSet></Shape>
  <Shape><PointSet>
    <GeoCoordinate containerField="coord" geoSystem='"UTM" "Z33" "S" "easting_first"'
                   point="499999 6400000 0   500011 6400150 0
                          500009 6400000 0   500021 6400150 0">
      <GeoOrigin USE="Pier" containerField="geoOrigin"/>
    </GeoCoordinate>
  </PointSet></Shape>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chart, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  const sdk::RenderItem *gate = nullptr, *fixes = nullptr;
  for (auto id : snapshot.added) {
    const auto &item = session->extractor().item(id);
    if (item.mesh && item.mesh->topology == sdk::Topology::Lines)
      gate = &item;
    if (item.mesh && item.mesh->topology == sdk::Topology::Points)
      fixes = &item;
  }
  if (snapshot.truncated || !gate || !fixes ||
      gate->mesh->indices.size() != 2 || fixes->mesh->indices.size() != 4)
    throw std::runtime_error("expected a buoy pair and four vessel fixes");
  const auto point = [](const sdk::RenderItem &item, std::size_t i) {
    return item.worldTransform.transformPoint(
        item.mesh->positions.at(item.mesh->indices.at(i)));
  };
  const auto west = point(*gate, 0), east = point(*gate, 1);
  // At the zone centre, grid metres = ground metres * 0.9996.
  constexpr double scale = 0.9996;
  if (!(std::abs(west.x + 16 / scale) < 0.001 &&
        std::abs(east.x - 16 / scale) < 0.001 &&
        std::abs(west.z + 100 / scale) < 0.001 &&
        std::abs(east.z - west.z) < 0.001))
    throw std::runtime_error("buoy coordinates disagree with the chart");

  std::cout << std::fixed << std::setprecision(3) << "Gate width "
            << east.x - west.x << " m\n";
  for (std::size_t i = 0; i < 4; i += 2) {
    const auto a = point(*fixes, i), b = point(*fixes, i + 1);
    // With Y up, north is negative Z. Only interpolate inside the track.
    if (!(b.z < west.z && west.z < a.z))
      throw std::runtime_error("fixes do not bracket the gate northbound");
    const double t = (west.z - a.z) / (b.z - a.z);
    const double x = std::lerp(a.x, b.x, t);
    constexpr double beam = 12;
    const double margin = std::min(x - west.x, east.x - x) - beam / 2;
    std::cout << "Track " << i / 2 + 1 << " at " << x << " m east, clearance "
              << margin << " m (" << (margin < 0 ? "overlap" : "clear")
              << ")\n";
    // Two thirds of the way between fixes, the centre is 7 or 17 grid
    // metres east of the pier. The latter exceeds the starboard limit.
    const double control = i == 0 ? 7 : 17;
    if (!(std::abs(x - control / scale) < 0.001 &&
          std::abs(margin - ((16 - control) / scale - beam / 2)) < 0.001))
      throw std::runtime_error("crossing disagrees with the control track");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Marine chart failed: " << error.what() << '\n';
  return 1;
}
