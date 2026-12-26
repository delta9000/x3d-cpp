// Compare two crest surveys with identical layer names in separate archives.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;

int main() {
  const std::string master =
      R"({"asset":{"version":"1.1"},"geometricError":0,"root":{
    "boundingVolume":{"sphere":[0,0,0,20]},"geometricError":0,
    "transform":[1,0,0,0,0,1,0,0,0,0,1,0,6378137,0,0,1],
    "contents":[{"uri":"before"},{"uri":"after"}]}})";
  const std::vector<std::uint8_t> bytes(master.begin(), master.end());
  // The same one-metre triangular plate in both epochs.
  const std::string plate = R"({"asset":{"version":"2.0"},"scene":0,
    "scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
    "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
    "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAAAAAAIC/"}],
    "bufferViews":[{"buffer":0,"byteLength":36}],
    "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,-1],"max":[1,0,0]}]})";
  auto archive = [&](const std::string &url, sdk::AssetKind) {
    if (url == "archive/a/plate.gltf" || url == "archive/b/plate.gltf")
      return sdk::AssetResult::makeReady({plate.begin(), plate.end()});
    const bool first = url == "site/before";
    if (!first && url != "site/after")
      return sdk::AssetResult::makeFailed();
    const std::string survey =
        R"({"asset":{"version":"1.1"},"groups":[{}],"geometricError":0,
      "root":{"boundingVolume":{"sphere":[0,0,0,2]},"geometricError":0,
      "transform":[0,1,0,0,0,0,1,0,1,0,0,0,)" +
        std::to_string(first ? 12.375 : 12.125) +
        R"(,0,0,1],"content":{"uri":"plate.gltf","group":0}}})";
    return sdk::AssetResult::makeReady({survey.begin(), survey.end()},
                                       first ? "archive/a/set.json"
                                             : "archive/b/set.json");
  };
  // Subtract the earth-fixed origin before creating float X3D transforms.
  tiles::Tileset levee(bytes, "site/root.json", archive,
                       sdk::assetResolversWithGltf(archive).inlineScene, {},
                       tiles::frameOf(bytes).origin);
  tiles::Selection frame;
  for (int i = 0; i < 6; ++i) {
    frame = levee.tick(std::array{tiles::View{}});
    if (!frame.pending)
      break;
  }
  if (!frame.errors.empty() || frame.pending || frame.contents.size() != 2)
    return 1;
  std::map<std::string, double> elevation;
  for (const auto &tile : frame.contents) {
    if (tile->group != 0 ||
        tile->uri !=
            tile->tilesetUri.substr(0, tile->tilesetUri.rfind('/') + 1) +
                "plate.gltf")
      return 1;
    auto s = sdk::RuntimeSession::create(tiles::placedDocumentOf(*tile));
    const auto id = s->fullSnapshot().added.at(0);
    auto &feed = s->extractor();
    const auto plateBox =
        feed.localBounds(id).transformed(feed.item(id).worldTransform);
    elevation[tile->tilesetUri] = plateBox.center().y;
  }
  const auto fall =
      elevation.at("archive/a/set.json") - elevation.at("archive/b/set.json");
  std::cout << elevation.size() << " surveys, crest drop " << 1000 * fall
            << " mm\n";
  return std::abs(fall - .25) < 1e-5 ? 0 : 1;
}
