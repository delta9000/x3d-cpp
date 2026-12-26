// Estimate track length and the steepest grade along the centre column of
// a synthetic funicular earthworks survey. Measure in the lower station frame.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// WGS84 spacing is in degrees. Rows advance north. The survey gives absolute
// elevations in decimetres, so yScale converts them to metres before
// projection.
constexpr auto survey = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <GeoElevationGrid geoSystem='"GD" "WE"' geoGridOrigin="60 4.9999 130"
                      xDimension="3" xSpacing="0.0001"
                      zDimension="5" zSpacing="0.0005" yScale="0.1"
                      height="1290 1300 1295
                              1290 1300 1295
                              1385 1395 1390
                              1595 1605 1600
                              1665 1675 1670">
      <GeoOrigin containerField="geoOrigin" geoCoords="60 5 130" rotateYUp="true"/>
    </GeoElevationGrid>
  </Shape>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(survey, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    throw std::runtime_error("expected one hillside");
  const auto &item = session->extractor().item(snapshot.added.front());
  if (!item.mesh || item.mesh->topology != sdk::Topology::Triangles ||
      item.mesh->indices.size() != 8 * 6)
    throw std::runtime_error("expected eight grid cells");

  // The mesh repeats shared corners. Recover the original row-major samples.
  const auto &mesh = *item.mesh;
  const auto sample = [&](std::size_t row, std::size_t column) {
    const auto &ids = mesh.latticeIndex;
    const auto corner = std::find(ids.begin(), ids.end(), row * 3 + column);
    if (corner == ids.end())
      throw std::runtime_error("missing survey sample");
    return item.worldTransform.transformPoint(
        mesh.positions.at(static_cast<std::size_t>(corner - ids.begin())));
  };
  auto a = sample(0, 1);
  const auto shoulder = sample(0, 0);
  if (!(std::hypot(a.x, a.y, a.z) < 0.001 &&
        std::abs(shoulder.x + 5.58011) < 0.001 &&
        std::abs(shoulder.y + 1) < 0.001))
    throw std::runtime_error("check station datum, height scale and longitude");

  // Independent controls from WGS84 Cartesian positions rotated into the
  // lower station tangent plane. Even a level approach dips with curvature.
  constexpr std::array grades{-0.00044, 17.05207, 37.69443, 12.56251};
  double length = 0, steepest = 0;
  std::cout << std::fixed << std::setprecision(4);
  for (std::size_t row = 1; row <= grades.size(); ++row) {
    const auto b = sample(row, 1);
    const double run = std::hypot(b.x - a.x, b.z - a.z);
    if (!(b.z < a.z && std::abs(run - 55.708) < 0.002))
      throw std::runtime_error("unexpected northward spacing");
    const double rise = b.y - a.y;
    const double grade = 100 * rise / run;
    length += std::hypot(run, rise);
    steepest = std::max(steepest, grade);
    std::cout << "Section " << row << " run " << run << " m, rise " << rise
              << " m, grade " << grade << "%\n";
    if (!(std::abs(grade - grades[row - 1]) < 0.001))
      throw std::runtime_error("grade disagrees with survey");
    a = b;
  }
  std::cout << "Track " << length << " m, steepest grade " << steepest << "%\n";
  if (!(std::abs(length - 227.8987) < 0.001))
    throw std::runtime_error("track length disagrees with survey");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Funicular survey failed: " << error.what() << '\n';
  return 1;
}
