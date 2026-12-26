// A trench scan has three returns but only two weighed potsherds.
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;
using namespace x3d::core;

SFNode named(const SFNode &parent, const std::string &name) {
  if (parent)
    for (const auto &n :
         sdk::readField<MFNode>(*parent, "value").value_or(MFNode{}))
      if (sdk::readField<std::string>(*n, "name") == name)
        return n;
  throw std::runtime_error("missing " + name);
}

int main() {
  const std::string json = R"({"asset":{"version":"1.1"},"geometricError":0,
    "root":{"boundingVolume":{"sphere":[0,0,0,2]},"geometricError":0,
            "content":{"uri":"trench.pnts"}}})";
  std::string fields = R"({"POINTS_LENGTH":3,"BATCH_LENGTH":2,
    "POSITION_QUANTIZED":{"byteOffset":0},"QUANTIZED_VOLUME_OFFSET":[0,0,0],
    "QUANTIZED_VOLUME_SCALE":[1,1,1],
    "BATCH_ID":{"byteOffset":18,"componentType":"UNSIGNED_BYTE"}})";
  std::string table = R"({"grams":[17,23]})";
  while ((28 + fields.size()) % 8)
    fields += ' ';
  while (table.size() % 8)
    table += ' ';
  // Little-endian pnts header, 3 xyz samples, IDs 1/0/1, 3 padding bytes.
  std::vector<std::uint8_t> tile{'p', 'n', 't', 's'};
  for (std::size_t n :
       std::array<std::size_t, 6>{1, 52 + fields.size() + table.size(),
                                  fields.size(), 24, table.size(), 0})
    for (int i = 0; i < 4; ++i)
      tile.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
  tile.insert(tile.end(), fields.begin(), fields.end());
  tile.insert(tile.end(), {0, 0, 0,   0,   0, 0, 255, 255, 0, 0, 0, 0,
                           0, 0, 255, 255, 0, 0, 1,   0,   1, 0, 0, 0});
  tile.insert(tile.end(), table.begin(), table.end());
  const std::vector<std::uint8_t> bytes(json.begin(), json.end());
  tiles::Tileset dig(
      bytes, "dig.json",
      [&](const auto &, auto) { return sdk::AssetResult::makeReady(tile); },
      {});
  std::array views{tiles::View{}};
  auto scan = dig.tick(views);
  if (scan.pending)
    scan = dig.tick(views);
  if (!scan.errors.empty() || scan.pending || scan.contents.size() != 1)
    return 1;
  const auto shape = scan.contents.front()->scene->rootNodes.at(0);
  const auto batch =
      named(sdk::readField<SFNode>(*shape, "metadata").value(), "batch");
  const auto rows = std::dynamic_pointer_cast<x3d::nodes::MetadataSet>(
      named(batch, "propertyTable"));
  const auto ids =
      sdk::readField<MFInt32>(*named(batch, "featureIds"), "value").value();
  if (!rows || ids != MFInt32{1, 0, 1} || tiles::featureProperties(*rows, 2))
    return 1;
  int total = 0;
  std::set<int> weighed;
  for (auto id : ids) {
    const auto row =
        tiles::featureProperties(*rows, static_cast<std::size_t>(id));
    const auto grams =
        sdk::readField<MFInt32>(*named(row, "grams"), "value").value().at(0);
    if (weighed.insert(id).second)
      total += grams;
  }
  std::cout << ids.size() << " returns, " << weighed.size() << " sherds, "
            << total << " g\n";
  return weighed.size() == 2 && total == 40 ? 0 : 1;
}
