// Estimate planting stock for two identical Web Mercator squares of tidal
// marsh.
#include "x3d/sdk.hpp"

#include <cmath>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

double footprint(int latitude, const std::string &northing) {
  // A map technician marked 100 x 100 map metres around each sample centre.
  auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><GeoElevationGrid geoSystem='"WM"' xDimension="2" zDimension="2"
      geoGridOrigin="-50 )" +
             northing + R"( 0" xSpacing="100" zSpacing="100" height="0 0 0 0">
      <GeoOrigin containerField="geoOrigin" geoCoords=")" +
             std::to_string(latitude) +
             R"( 0 0" rotateYUp="true"/>
    </GeoElevationGrid></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto &mesh = s->extractor().item(s->fullSnapshot().added.at(0)).mesh;
  if (!mesh || mesh->indices.size() != 6)
    throw std::runtime_error("expected two ground triangles");
  double area = 0;
  for (std::size_t i = 0; i < 6; i += 3) {
    const auto a = mesh->positions.at(mesh->indices.at(i));
    const auto b = mesh->positions.at(mesh->indices.at(i + 1));
    const auto c = mesh->positions.at(mesh->indices.at(i + 2));
    area += std::abs((b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x)) / 2;
  }
  return area;
}

int main() {
  const double equator = footprint(0, "-50");
  const double north = footprint(60, "8399687.889818");
  // WGS84 ellipsoid area per projected unit is
  // cos²(lat) (1-e²) / (1-e² sin²(lat))². Even at the equator it is below 1.
  constexpr double e2 = 0.00669437999014;
  const double control = 2500 * (1 - e2) / std::pow(1 - 0.75 * e2, 2);
  const auto plants = std::ceil(north * 2);
  std::cout << "Equatorial plot " << equator << " m2, northern plot " << north
            << " m2, northern order " << plants << " plugs at 2 per m2\n";
  return std::abs(equator - 10000 * (1 - e2)) < .02 &&
                 std::abs(north - control) < .02 &&
                 plants == std::ceil(control * 2)
             ? 0
             : 1;
}
