// A delayed red channel should not stall the green and blue aurora scans.
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace tiles = x3d::tiles;

int main() {
  const std::string manifest = R"({"asset":{"version":"1.1"},"geometricError":0,
    "root":{"boundingVolume":{"sphere":[0,0,0,1]},"geometricError":0,
    "contents":[{"uri":"630.pnts"},{"uri":"558.pnts"},{"uri":"428.pnts"}]}})";
  const std::vector<std::uint8_t> bytes(manifest.begin(), manifest.end());
  // One co-located return in each wavelength band, colour supplied at fetch
  // time.
  std::string fields =
      R"({"POINTS_LENGTH":1,"POSITION":{"byteOffset":0},"RGB":{"byteOffset":12}})";
  while ((28 + fields.size()) % 8)
    fields += ' ';
  std::vector<std::uint8_t> point{'p', 'n', 't', 's'};
  for (auto n : std::array<std::size_t, 6>{1, 44 + fields.size(), fields.size(),
                                           16, 0, 0})
    for (int i = 0; i < 4; ++i)
      point.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
  point.insert(point.end(), fields.begin(), fields.end());
  point.resize(point.size() + 16);
  auto observe = [&](std::size_t slots) {
    tiles::Limits limits;
    limits.requestsPerTick = 1;
    limits.inFlightRequests = slots;
    int calls = 0;
    auto fetch = [&](const std::string &url, sdk::AssetKind) {
      ++calls;
      if (url == "630.pnts")
        return sdk::AssetResult::makePending();
      auto sample = point;
      sample[sample.size() - (url == "558.pnts" ? 3 : 2)] = 255;
      return sdk::AssetResult::makeReady(sample);
    };
    tiles::Tileset camera(bytes, "allsky.json", fetch, {}, limits);
    std::set<std::string> bands;
    int first = 0;
    for (int tick = 1; tick <= 8; ++tick) {
      const int before = calls;
      const auto image = camera.tick(std::array{tiles::View{}});
      if (calls - before > 1 || !image.pending || !image.errors.empty())
        throw std::runtime_error("unexpected bandwidth or channel status");
      bands.clear();
      for (const auto &layer : image.contents)
        bands.insert(layer->uri);
      if (!first && !bands.empty())
        first = tick;
    }
    std::cout << slots << (slots == 1 ? " slot, " : " slots, ") << bands.size()
              << " bands after 8 ticks";
    if (first)
      std::cout << ", first image on tick " << first;
    std::cout << '\n';
    return bands;
  };
  const auto stalled = observe(1), live = observe(2);
  return stalled.empty() &&
                 live == std::set<std::string>{"558.pnts", "428.pnts"}
             ? 0
             : 1;
}
