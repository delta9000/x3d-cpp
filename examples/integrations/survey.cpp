// Survey a synthetic four-stake parcel straddling the 180-degree meridian.
// The crew needs the horizontal land area and the length of fencing on slopes.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// WGS84 latitude, longitude and ellipsoid height. The first stake is the
// local datum. Subtracting longitudes directly would miss the short crossing.
constexpr auto parcel = R"X3D(
<X3D profile="Immersive" version="4.0">
  <head><component name="Geospatial" level="1"/></head>
  <Scene>
    <Shape>
      <IndexedLineSet coordIndex="0 1 2 3 0 -1">
        <GeoCoordinate containerField="coord" geoSystem='"GD" "WE"'
          point="-16.80000  179.99970 42.0
                 -16.79995 -179.99965 44.2
                 -16.79950 -179.99976 46.4
                 -16.79960  179.99963 43.5">
          <GeoOrigin containerField="geoOrigin" rotateYUp="true"
                     geoCoords="-16.80000 179.99970 42.0"/>
        </GeoCoordinate>
      </IndexedLineSet>
    </Shape>
  </Scene>
</X3D>)X3D";

void check(const char *quantity, double observed, double expected,
           double tolerance) {
  if (!std::isfinite(observed) || std::abs(observed - expected) > tolerance) {
    std::cerr << quantity << " expected " << expected << " +/- " << tolerance
              << ", got " << observed << '\n';
    throw std::runtime_error("survey control check failed");
  }
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(parcel, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.added.size() != 1)
    throw std::runtime_error("expected one parcel boundary");
  const auto &item = session->extractor().item(snapshot.added.front());
  if (!item.mesh || item.mesh->topology != sdk::Topology::Lines ||
      item.mesh->indices.size() != 8)
    throw std::runtime_error("expected four indexed survey legs");

  const auto stake = [&](std::size_t i) {
    return item.worldTransform.transformPoint(
        item.mesh->positions.at(item.mesh->indices.at(i)));
  };
  // Independent WGS84 control values from geocentric positions rotated
  // into a tangent frame at stake 1. X3D's axes are east, up and south.
  const auto origin = stake(0);
  check("datum offset (m)", std::hypot(origin.x, origin.y, origin.z), 0, 0.001);
  const auto next = stake(1);
  check("easting (m)", next.x, 69.289, 0.005);
  check("northing (m)", -next.z, 5.533, 0.005);
  check("rise (m)", next.y, 2.200, 0.005);

  double twiceArea = 0;
  double fence = 0;
  std::cout << std::fixed << std::setprecision(3);
  for (std::size_t i = 0; i < item.mesh->indices.size(); i += 2) {
    const auto a = stake(i);
    const auto b = stake(i + 1);
    // Signed shoelace sum in the east/north plane. Keep elevation for wire.
    twiceArea +=
        static_cast<double>(a.z) * b.x - static_cast<double>(a.x) * b.z;
    const double length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
    fence += length;
    std::cout << "Leg " << i / 2 + 1 << "  " << length << " m\n";
  }
  const double area = twiceArea / 2;
  check("counterclockwise area (m^2)", area, 3238.301, 0.05);
  check("slope perimeter (m)", fence, 231.695, 0.005);
  std::cout << "Plan area " << area << " m^2, fence length " << fence << " m\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Survey failed: " << error.what() << '\n';
  return 1;
}
