// Simulate which drifter positions can subscribe to a Pacific forecast tile.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace tiles = x3d::tiles;
namespace geo = x3d::runtime::geo;
namespace sdk = x3d::sdk;

int main() {
  // Wrapped region spans 179 E to 179 W. Region heights use ellipsoid metres.
  const std::string json = R"({"asset":{"version":"1.1"},"geometricError":0,
    "root":{"boundingVolume":{"region":[3.124139361,-0.02,-3.124139361,0.02,-10,10]},
      "transform":[1,0,0,0,0,1,0,0,0,0,1,0,-6378137,0,0,1],
      "viewerRequestVolume":{"region":[3.124139361,-0.02,-3.124139361,0.02,-3,3]},
      "geometricError":0,"content":{"uri":"wave.gltf"}}})";
  const std::vector<std::uint8_t> bytes(json.begin(), json.end());
  const auto frame = tiles::frameOf(bytes);
  int polls = 0;
  tiles::Tileset patch(
      bytes, "pacific/drift.json",
      [&](const std::string &uri, sdk::AssetKind) {
        if (uri != "pacific/wave.gltf")
          return sdk::AssetResult::makeFailed();
        ++polls;
        return sdk::AssetResult::makePending(); // observe admission before any
                                                // download
      },
      {}, {}, frame.origin);
  auto buoy = [&](double longitude, double height, bool covered) {
    x3d::core::SFVec3d ecef;
    if (!geo::toGeocentric({}, {0, longitude, height}, ecef,
                           geo::builtinProjection()))
      throw std::runtime_error("invalid drifter position");
    std::array views{tiles::View{}};
    views[0].eye = frame.origin.toWorldD(ecef);
    const int before = polls;
    const auto result = patch.tick(views);
    std::cout << longitude << " degrees, " << height << " m, " << polls - before
              << " polls\n";
    if (!result.errors.empty() || result.pending != covered ||
        polls - before != int(covered))
      throw std::runtime_error("unexpected forecast coverage");
    return views[0].eye.x;
  };
  const auto west = buoy(179.99, 0, true);
  const auto east = buoy(-179.99, 0, true);
  buoy(180, 3.1, false);
  buoy(178.99, 0, false);
  buoy(0, 0, false);
  // At the equator 0.02 degrees spans about 2226.39 m.
  std::cout << "Forecast crossing " << east - west << " m, " << polls
            << " total polls\n";
  return west < 0 && east > 0 && east - west > 2226.38 && east - west < 2226.40
             ? 0
             : 1;
}
