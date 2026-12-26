// The guide's tablet and an off-axis wall share a map of a coral colony.
// ADD detail contributes satellite polyps while keeping the main colony.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;

int main() {
  const std::string json = R"({"asset":{"version":"1.1"},"geometricError":1,
    "root":{"boundingVolume":{"sphere":[0,0,0,10]},"geometricError":1,"refine":"ADD",
    "content":{"uri":"centre.glb"},"children":[
    {"boundingVolume":{"sphere":[0,0,0,1]},"geometricError":0,
     "transform":[1,0,0,0,0,1,0,0,0,0,1,0,5,0,0,1],"content":{"uri":"east.glb"}},
    {"boundingVolume":{"sphere":[0,0,0,1]},"geometricError":0,
     "transform":[1,0,0,0,0,1,0,0,0,0,1,0,-5,0,0,1],"content":{"uri":"west.glb"}}]}})";
  const std::vector<std::uint8_t> bytes(json.begin(), json.end());
  auto marker = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Shape><Sphere radius="0.5"/></Shape></Scene></X3D>)",
      sdk::Encoding::XML));
  const auto model =
      sdk::writeGlb(marker->extractor(), marker->fullSnapshot().added);
  auto assets = [&](const auto &, auto) {
    return sdk::AssetResult::makeReady({model.begin(), model.end()});
  };
  tiles::Tileset wall(bytes, "coral.json", assets,
                      sdk::assetResolversWithGltf(assets).inlineScene);
  std::array views{tiles::View{}, tiles::View{}};
  for (auto &v : views) {
    v.eye.z = 110;
    v.verticalFov = std::numbers::pi / 2;
    v.heightPixels = 400;
  }
  // W = 110 - z. The wall's Y = 2y + 0.75W shifts the image without zooming.
  views[1].worldToClip = x3d::runtime::Mat4{
      {2, 0, 0, 0, 0, 2, 0, 0, 0, -.75f, -1, -1, 0, 82.5f, 108, 110}};
  auto survey = [&](std::size_t screens, double threshold,
                    const std::set<double> &expected) {
    tiles::Selection frame;
    for (int i = 0; i < 5; ++i) {
      frame = wall.tick(std::span(views).first(screens), threshold);
      if (!frame.pending)
        break;
    }
    std::set<double> east;
    for (const auto &c : frame.contents)
      east.insert(c->placements.at(0)[12]);
    std::cout << screens << " displays, " << threshold << " px limit, "
              << east.size() << " markers\n";
    if (frame.pending || !frame.errors.empty() || east != expected ||
        east.size() != frame.contents.size())
      throw std::runtime_error("coral layer mismatch");
  };
  // One metre of error at a 100 m surface distance projects to 2 or 4 px.
  survey(1, 3, {0});
  survey(2, 4, {0});
  survey(2, 3, {-5, 0, 5});
  survey(1, 3, {0});
}
