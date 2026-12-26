// A planner zooms in to measure roof area for solar panels. The overview
// spans an alley. Only quote the detailed estimate once both blocks arrive.
#include "x3d/import.hpp"
#include "x3d/session.hpp"
#include "x3d/tiles.hpp"

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;
namespace {
constexpr auto district = R"({"asset":{"version":"1.1"},"geometricError":50,
 "root":{"boundingVolume":{"sphere":[0,0,0,50]},"geometricError":5,
 "refine":"REPLACE","content":{"uri":"overview.glb"},"children":[
 {"boundingVolume":{"sphere":[0,0,0,26]},"geometricError":0,
  "transform":[1,0,0,0,0,1,0,0,0,0,1,0,-20,0,0,1],"content":{"uri":"west.glb"}},
 {"boundingVolume":{"sphere":[0,0,0,26]},"geometricError":0,
  "transform":[1,0,0,0,0,1,0,0,0,0,1,0,20,0,0,1],"content":{"uri":"east.glb"}}
 ]}})";

std::string block(int width) {
  auto xml = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform translation="0 6 0"><Shape><Box size=")" +
             std::to_string(width) +
             R"( 12 24"/></Shape></Transform></Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  return sdk::writeGlb(session->extractor(), session->fullSnapshot().added);
}
} // namespace

int main() try {
  // Cache the bytes. Selection and glTF import can request the same URL.
  const auto overview = block(76), detail = block(36);
  bool delivered = false;
  int reads = 0;
  const auto assets = [&](const std::string &url, sdk::AssetKind kind) {
    if (kind != sdk::AssetKind::Inline)
      return sdk::AssetResult::makeFailed();
    if (url == "memory://city/east.glb" && !delivered)
      return sdk::AssetResult::makePending();
    const bool coarse = url == "memory://city/overview.glb";
    if (!coarse && url != "memory://city/west.glb" &&
        url != "memory://city/east.glb")
      return sdk::AssetResult::makeFailed();
    ++reads;
    const auto &bytes = coarse ? overview : detail;
    return sdk::AssetResult::makeReady({bytes.begin(), bytes.end()});
  };
  const std::string json = district;
  const std::vector<std::uint8_t> bytes(json.begin(), json.end());
  // A standalone tileset is Z-up. Use frameOf to put height on X3D Y.
  tiles::Tileset city(bytes, "memory://city/tileset.json", assets,
                      sdk::assetResolversWithGltf(assets).inlineScene, {},
                      tiles::frameOf(bytes).origin);
  tiles::View view;
  view.verticalFov = std::numbers::pi / 2;
  view.heightPixels = 800;
  std::cout << "eye_m,pending,blocks,roof_m2,ready_reads\n";
  auto visit = [&](int eye, bool waiting, bool refined) {
    view.eye.z = eye;
    tiles::Selection visible;
    for (int i = 0; i < 8; ++i) {
      visible = city.tick(std::span(&view, 1), 10);
      if (!visible.errors.empty())
        throw std::runtime_error(visible.errors.front());
      if (!visible.pending)
        break;
    }
    double roof = 0, centerSum = 0;
    for (const auto &tile : visible.contents) {
      auto scene = sdk::RuntimeSession::create(tiles::placedDocumentOf(*tile));
      auto &feed = scene->extractor();
      const auto id = scene->fullSnapshot().added.at(0);
      const auto box =
          feed.localBounds(id).transformed(feed.item(id).worldTransform);
      if (box.empty || std::abs(box.center().x) != (refined ? 20 : 0))
        throw std::runtime_error("incorrect block placement");
      centerSum += box.center().x;
      roof += box.size().x * box.size().z;
    }
    std::cout << eye << ',' << visible.pending << ',' << visible.contents.size()
              << ',' << roof << ',' << reads << '\n';
    if (visible.pending != waiting ||
        visible.contents.size() != (refined ? 2u : 1u) ||
        !(std::abs(centerSum) < 0.001 &&
          std::abs(roof - (refined ? 1728 : 1824)) < 0.01))
      throw std::runtime_error("wrong coverage at " + std::to_string(eye) +
                               " m");
  };
  // At 250 m the projected error is exactly 5 * 400 / (250 - 50) = 10 px.
  visit(250, false, false);
  visit(249, true, false);
  delivered = true;
  visit(249, false, true);
  visit(300, false, false);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "District map failed: " << e.what() << '\n';
  return 1;
}
