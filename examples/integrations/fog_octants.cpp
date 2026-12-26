// Budget a fog radar download from sparse octree occupancy before payloads
// arrive.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace tiles = x3d::tiles;
namespace sdk = x3d::sdk;

int main() {
  const std::string manifest =
      R"({"asset":{"version":"1.1"},"geometricError":10,
    "root":{"geometricError":10,"refine":"ADD",
      "boundingVolume":{"box":[0,0,0,100,0,0,0,100,0,0,0,100]},
      "content":{"uri":"{level}/{x}-{y}-{z}.pnts"},
      "implicitTiling":{"subdivisionScheme":"OCTREE","subtreeLevels":2,
        "availableLevels":2,"subtrees":{"uri":"index/{level}.json"}}}})";
  const std::vector<std::uint8_t> bytes(manifest.begin(), manifest.end());
  const std::string tree = R"({"buffers":[{"uri":"cells.bin","byteLength":2}],
    "bufferViews":[{"buffer":0,"byteLength":2}],"tileAvailability":{"constant":1},
    "contentAvailability":[{"bitstream":0,"availableCount":3}],
    "childSubtreeAvailability":{"constant":0}})";
  std::set<std::string> cells;
  auto radar = [&](const std::string &uri, sdk::AssetKind) {
    if (uri == "fog/index/0.json")
      return sdk::AssetResult::makeReady({tree.begin(), tree.end()});
    // Bit zero is the empty root. Child flags follow in Morton order.
    if (uri == "fog/index/cells.bin")
      return sdk::AssetResult::makeReady({0x42, 0x01});
    if (!uri.ends_with(".pnts"))
      return sdk::AssetResult::makeFailed();
    cells.insert(uri);
    return sdk::AssetResult::makePending();
  };
  tiles::Limits limits;
  limits.subtreeBits = 63;
  bool rejected = false;
  try {
    tiles::Tileset small(bytes, "fog/set.json", radar, {}, limits);
  } catch (const std::runtime_error &e) {
    rejected = std::string(e.what()).find("availability") != std::string::npos;
  }
  // A two-level octree must allow 8² possible child subtrees even when empty.
  limits.subtreeBits = 64;
  tiles::Tileset fog(bytes, "fog/set.json", radar, {}, limits);
  const std::array views{tiles::View{}};
  for (int i = 0; i < 8 && cells.size() < 3; ++i) {
    const auto pass = fog.tick(views);
    if (!pass.pending || !pass.errors.empty())
      return 1;
  }
  const std::set<std::string> expected{"fog/1/0-0-0.pnts", "fog/1/1-0-1.pnts",
                                       "fog/1/1-1-1.pnts"};
  std::cout << cells.size() << " occupied octants, " << cells.size() * 1000000
            << " m3 to download, 63-bit limit refused " << rejected << '\n';
  return rejected && cells == expected ? 0 : 1;
}
