// Price a roof repair by slope. Red marks replacement slate, blue marks
// sound slate. The contractor bundles each slope's order separately.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  auto roof = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
        <Shape><ElevationGrid xDimension="3" zDimension="3" xSpacing="4" zSpacing="2"
            height="0 3 0  0 3 0  0 3 0" colorPerVertex="false" normalPerVertex="false"
            solid="false" ccw="true" creaseAngle="2">
          <Color color="1 0 0  0 0 1  1 0 0  1 0 0"/>
        </ElevationGrid></Shape>
      </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto frame = roof->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto grid = roof->extractor().item(frame.added.front()).mesh;
  if (!grid || grid->indices.size() != 24)
    return 1;

  // Each triangle's horizontal area is its surface area times normal.y.
  // Keep separate corners even at the same ridge station.
  std::array<double, 2> repair{};
  bool sound = false, broken = false;
  for (std::size_t i = 0; i < grid->indices.size(); i += 3) {
    const auto a = grid->indices[i], b = grid->indices[i + 1],
               c = grid->indices[i + 2];
    const auto p = grid->positions.at(a), q = grid->positions.at(b),
               r = grid->positions.at(c);
    const auto n = grid->normals.at(a);
    if (!(std::abs(n.y - .8) < 1e-5 && n == grid->normals.at(b) &&
          n == grid->normals.at(c)))
      return 1;
    const bool replace = grid->colors.at(a).r > 0.5f;
    for (auto corner : {a, b, c}) {
      if (grid->latticeIndex.at(corner) == 1) {
        if (replace)
          broken = true;
        else
          sound = true;
      }
    }
    if (replace) {
      const auto plan =
          std::abs((q.x - p.x) * (r.z - p.z) - (q.z - p.z) * (r.x - p.x)) / 2;
      repair[n.x > 0] += plan / n.y;
    }
  }
  // Each 3-4-5 roof section covers 10 square metres. Bundles cover 6.
  const auto bundles = std::ceil(repair[0] / 6) + std::ceil(repair[1] / 6);
  std::cout << "West " << repair[0] << " m^2, east " << repair[1] << " m^2, "
            << bundles << " bundles\n";
  return !(sound && broken && std::abs(repair[0] - 20) < .001 &&
           std::abs(repair[1] - 10) < .001 && bundles == 6);
}
