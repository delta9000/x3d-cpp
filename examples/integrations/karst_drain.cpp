// Route two sinking streams through a limestone fracture network. Assume
// gravity flow and divide discharge in proportion to grade times relative
// permeability. The steepest fracture is sealed by clay.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  // Three surveyed polylines share junction 2. Permeabilities follow
  // successive segments, including the second line surveyed uphill.
  constexpr auto rock = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Transform translation="0 -60 0" scale="1 1 2">
      <Shape>
        <IndexedLineSet coordIndex="0 2 3 -1  4 2 1 -1  2 5 -1">
          <MetadataDouble DEF="Rock" containerField="metadata"
              name="relative_permeability" value="1 2 1 1 0"/>
          <Coordinate point="-10 15 0   0 14 -5   0 10 0
                              10 8 0    0 4 5    -6 0 4"/>
        </IndexedLineSet>
      </Shape>
    </Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(rock, sdk::Encoding::XML));
  const auto k = sdk::readField<x3d::core::MFDouble>(
                     *session->scene().defs.at("Rock"), "value")
                     .value();
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("incomplete fracture survey");
  const auto &item = session->extractor().item(frame.added.front());
  const auto &mesh = item.mesh;
  if (!mesh || mesh->topology != sdk::Topology::Lines || k.size() != 5 ||
      mesh->indices.size() != 2 * k.size())
    throw std::runtime_error("missing fracture or permeability");

  // Rejoin the copies of a junction made at each polyline break.
  std::array<x3d::core::SFVec3f, 6> stations{};
  for (std::size_t i = 0; i < mesh->positions.size(); ++i)
    stations.at(mesh->sourceCoordIndex.at(i)) =
        item.worldTransform.transformPoint(mesh->positions[i]);
  std::array<std::vector<std::pair<std::size_t, double>>, 6> drains;
  std::array<double, 6> sum{};
  for (std::size_t i = 0; i < k.size(); ++i) {
    auto a = mesh->sourceCoordIndex.at(mesh->indices[2 * i]);
    auto b = mesh->sourceCoordIndex.at(mesh->indices[2 * i + 1]);
    if (stations[a].y < stations[b].y)
      std::swap(a, b);
    const auto p = stations[a], q = stations[b];
    const double run = std::hypot(p.x - q.x, p.z - q.z);
    if (!(run > 0 && k[i] >= 0))
      throw std::runtime_error("invalid fracture properties");
    const double weight = k[i] * (p.y - q.y) / run;
    if (weight > 0) {
      drains[a].emplace_back(b, weight);
      sum[a] += weight;
    }
  }

  std::array<std::size_t, 6> order{};
  std::iota(order.begin(), order.end(), 0);
  std::sort(order.begin(), order.end(),
            [&](auto a, auto b) { return stations[a].y > stations[b].y; });
  std::array<double, 6> flow{7, 5}; // litres per second at the two sinks
  for (auto a : order)
    for (auto [b, weight] : drains[a])
      flow[b] += flow[a] * weight / sum[a];

  std::cout << stations.size() << " stations, " << mesh->positions.size()
            << " mesh vertices\nJunction " << flow[2] << " L/s, springs "
            << flow[3] << " and " << flow[4] << " L/s, sealed branch "
            << flow[5] << " L/s\n";
  // The open branches both run 10 m and drop 2 and 6 m. Doubling the
  // permeability of the shallow branch gives a 4:6 split.
  if (!(flow[2] == 12 && std::abs(flow[3] - 4.8) < 1e-6 &&
        std::abs(flow[4] - 7.2) < 1e-6 && flow[5] == 0))
    throw std::runtime_error("discharge balance failed");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Karst drainage failed: " << e.what() << '\n';
  return 1;
}
