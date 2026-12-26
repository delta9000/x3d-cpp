// An ice road map reuses a pair of reflective posts as a driver doubles back.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;

int main() {
  constexpr auto pair = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform translation="-4 1 0"><Shape DEF="Post"><Cylinder radius=".05" height="2"/></Shape></Transform>
    <Transform translation="4 1 0"><Shape USE="Post"/></Transform>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(pair, sdk::Encoding::XML));
  const auto glb = sdk::writeGlb(s->extractor(), s->fullSnapshot().added);
  const std::string manifest = R"({"asset":{"version":"1.1"},"geometricError":0,
    "root":{"boundingVolume":{"sphere":[0,0,0,6]},"geometricError":0,
    "viewerRequestVolume":{"box":[0,0,0,10,0,0,0,50,0,0,0,5]},
    "content":{"uri":"posts.glb"}}})";
  const std::vector<std::uint8_t> bytes(manifest.begin(), manifest.end());
  int reads = 0;
  auto storage = [&](const std::string &url, sdk::AssetKind) {
    if (url != "road/posts.glb")
      return sdk::AssetResult::makeFailed();
    return sdk::AssetResult::makeReady({glb.begin(), glb.end()});
  };
  // Count transfers separately from a model decoder reading the same bytes.
  tiles::Tileset road(
      bytes, "road/set.json",
      [&](const auto &url, auto kind) {
        ++reads;
        return storage(url, kind);
      },
      sdk::assetResolversWithGltf(storage).inlineScene);
  auto drive = [&](double y, int expectedReads) {
    std::array views{tiles::View{}};
    views[0].eye.y = y;
    auto frame = road.tick(views);
    for (int n = 0; n < 4 && frame.pending; ++n)
      frame = road.tick(views);
    if (frame.pending || !frame.errors.empty())
      throw std::runtime_error("marker load failed");
    std::size_t posts = 0;
    for (const auto &record : frame.contents) {
      auto copy =
          sdk::RuntimeSession::create(tiles::documentOf(*record->scene));
      posts += copy->fullSnapshot().added.size();
    }
    std::cout << "At " << y << " m, " << posts << " posts and " << reads
              << " transfers\n";
    if (posts != (y > 50 || y < -50 ? 0u : 2u) || reads != expectedReads)
      throw std::runtime_error("incorrect stop or cache lifetime");
  };
  drive(-51, 0);
  drive(-50, 1);
  drive(70, 1);
  drive(30, 1);
  road.tick({}); // closing the map releases even recently used content
  drive(30, 2);
}
