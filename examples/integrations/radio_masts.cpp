// Two field masts use one model, two scale records and a shared earth-fixed
// datum.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;

int main() {
  const std::string json = R"({"asset":{"version":"1.0"},"geometricError":0,
    "root":{"boundingVolume":{"sphere":[6378137,0,0,50]},"geometricError":0,
    "content":{"uri":"pair.i3dm"}}})";
  const std::vector<std::uint8_t> bytes(json.begin(), json.end());
  std::string table = R"({"INSTANCES_LENGTH":2,"RTC_CENTER":[6378137,0,0],
    "EAST_NORTH_UP":true,"POSITION_QUANTIZED":{"byteOffset":0},
    "QUANTIZED_VOLUME_OFFSET":[0.125,0,0],"QUANTIZED_VOLUME_SCALE":[1,30,1],
    "SCALE_NON_UNIFORM":{"byteOffset":12}})";
  while (table.size() % 8)
    table += ' ';
  std::vector<std::uint8_t> pair{'i', '3', 'd', 'm'};
  auto word = [&](std::uint32_t n) {
    for (int i = 0; i < 4; ++i)
      pair.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
  };
  const auto n = static_cast<std::uint32_t>(table.size());
  for (auto h : {1u, 80 + n, n, 40u, 0u, 0u, 0u})
    word(h);
  // Two east offsets use the endpoints of the unsigned 16-bit range.
  pair.insert(pair.end(), table.begin(), table.end());
  pair.insert(pair.end(), {0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 0, 0});
  for (float scale : {1.f, 1.f, 2.f, 1.f, 1.f, 3.f})
    word(std::bit_cast<std::uint32_t>(scale));
  word(0);
  pair.insert(pair.end(), {'m', 'a', 's', 't', '.', 'x', '3', 'd'});
  int decodes = 0;
  auto model = [&](const auto &urls, const auto &) {
    if (urls.at(0) != "mast.x3d")
      return std::shared_ptr<x3d::runtime::Scene>{};
    ++decodes;
    auto doc =
        sdk::parseDocument(R"(<X3D profile="Interchange" version="4.0"><Scene>
      <Transform translation="0 2 0"><Shape><Cylinder height="4" radius="0.1"/></Shape></Transform>
    </Scene></X3D>)",
                           sdk::Encoding::XML);
    return std::make_shared<x3d::runtime::Scene>(std::move(doc.scene));
  };
  tiles::Tileset site(
      bytes, "radio/map.json",
      [&](const auto &, auto) { return sdk::AssetResult::makeReady(pair); },
      model, {}, tiles::frameOf(bytes).origin);
  const std::array views{tiles::View{}};
  auto frame = site.tick(views);
  if (frame.pending)
    frame = site.tick(views);
  if (frame.pending || !frame.errors.empty() || frame.contents.size() != 1)
    return 1;
  auto scene = sdk::RuntimeSession::create(
      tiles::placedDocumentOf(*frame.contents.front()));
  auto &feed = scene->extractor();
  const auto ids = scene->fullSnapshot().added;
  if (ids.size() != 2 || decodes != 1)
    return 1;
  bool westSeen = false, eastSeen = false;
  for (auto id : ids) {
    const auto box =
        feed.localBounds(id).transformed(feed.item(id).worldTransform);
    const auto east = box.center().x;
    const auto top = box.center().y + box.size().y / 2;
    std::cout << "East " << east << " m, mast tip " << top << " m, " << decodes
              << " decode\n";
    westSeen |= std::abs(east) < .001 && std::abs(top - 8.125) < .001;
    eastSeen |= std::abs(east - 30) < .001 && std::abs(top - 12.125) < .001;
  }
  return westSeen && eastSeen ? 0 : 1;
}
