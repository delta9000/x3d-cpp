// Run a four-wire sorting network directly from its schematic.
// Each vertical segment joins two wires at one parallel stage.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
using Stage = std::vector<std::pair<int, int>>;
struct Network {
  std::array<Stage, 3> stages;
  bool conflict = false;
};

Network schematic(bool broken) {
  // Move the one-based grid to zero-based stage and wire numbers.
  std::string xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="-1 -1 0"><Shape>
      <IndexedLineSet coordIndex="0 1 -1 2 3 -1 4 6 -1 5 7 -1 8 9 -1">
        <Coordinate point="1 1 0, 1 2 0, 1 3 0, 1 4 0,
                           2 1 0, 2 2 0, 2 3 0, 2 4 0, 3 2 0, 3 3 0"/>
      </IndexedLineSet>
    </Shape></Transform>
  </Scene></X3D>)";
  if (broken)
    xml.erase(xml.find("-1 2 3"), 2); // Join the first two comparators.
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing schematic");
  const auto &item = session->extractor().item(frame.added.front());
  const auto &mesh = item.mesh;
  if (!mesh || mesh->topology != sdk::Topology::Lines)
    throw std::runtime_error("expected comparator lines");
  auto pin = [&](std::size_t i) {
    return item.worldTransform.transformPoint(
        mesh->positions.at(mesh->indices.at(i)));
  };
  Network net;
  std::array<std::array<bool, 4>, 3> used{};
  for (std::size_t i = 0; i < mesh->indices.size(); i += 2) {
    const auto a = pin(i), b = pin(i + 1);
    if (!(a.x == b.x && a.x >= 0 && a.x < 3 && a.x == std::floor(a.x) &&
          a.y >= 0 && a.y < b.y && b.y < 4 && a.y == std::floor(a.y) &&
          b.y == std::floor(b.y)))
      throw std::runtime_error("invalid comparator endpoints");
    const auto stage = static_cast<std::size_t>(a.x);
    const int lo = static_cast<int>(a.y), hi = static_cast<int>(b.y);
    if (used[stage][lo] || used[stage][hi])
      net.conflict = true;
    used[stage][lo] = used[stage][hi] = true;
    net.stages[stage].emplace_back(lo, hi);
  }
  return net;
}
} // namespace

int main() try {
  const auto bad = schematic(true), good = schematic(false);
  const auto &stages = good.stages;
  if (!bad.conflict || good.conflict || bad.stages[0].size() != 3 ||
      stages[0].size() != 2 || stages[1].size() != 2 || stages[2].size() != 1)
    throw std::runtime_error("incorrect wiring diagnosis");
  std::cout << "Rejected three comparators sharing four wires in stage 1\n";

  // Break ties by the original wire. Nonadjacent swaps can reverse equals.
  for (int mask = 0; mask < 16; ++mask) {
    std::array<std::pair<int, char>, 4> records;
    for (int i = 0; i < 4; ++i)
      records[i] = {(mask >> i) & 1, static_cast<char>('A' + i)};
    auto expected = records;
    std::stable_sort(expected.begin(), expected.end(),
                     [](auto a, auto b) { return a.first < b.first; });
    for (const auto &stage : stages) {
      for (auto [a, b] : stage)
        if (records[b] < records[a])
          std::swap(records[a], records[b]);
      if (mask == 7) {
        for (auto [key, id] : records)
          std::cout << key << id << ' ';
        std::cout << '\n';
      }
    }
    if (records != expected)
      throw std::runtime_error("lost a record or reversed a tie");
  }
  std::cout << "Stable on all 16 binary inputs\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Sorting network: " << e.what() << '\n';
  return 1;
}
