// Quote laser travel and scrap for a slotted blank. Shared triangulation
// edges are internal to the sheet and must never become cutting instructions.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;

namespace {
constexpr auto part = R"(<X3D profile="Interchange" version="4.0">
  <head><unit category="length" name="millimetre" conversionFactor="0.001"/></head>
  <Scene>
    <Shape>
      <IndexedFaceSet convex="false" coordIndex="0 1 2 3 4 5 6 7 -1">
        <Coordinate point="0 0 0  400 0 0  400 300 0  260 300 0
                           260 100 0  140 100 0  140 300 0  0 300 0"/>
      </IndexedFaceSet>
    </Shape>
  </Scene>
</X3D>)";

struct Edge {
  int uses = 0;
  double length = 0;
};
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(part, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one complete blank");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->sourceCoordIndex.size() != mesh->positions.size())
    throw std::runtime_error("missing triangle to source mapping");

  // The feed can expand one authoring vertex into several mesh vertices.
  // Join the two copies of each internal edge by original coordinate IDs.
  std::map<std::pair<std::uint32_t, std::uint32_t>, Edge> edges;
  double area = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    double twiceArea = 0;
    for (std::size_t j = 0; j < 3; ++j) {
      const auto a = mesh->indices.at(i + j);
      const auto b = mesh->indices.at(i + (j + 1) % 3);
      const auto p = mesh->positions.at(a), q = mesh->positions.at(b);
      auto &edge = edges[std::minmax(mesh->sourceCoordIndex.at(a),
                                     mesh->sourceCoordIndex.at(b))];
      if (++edge.uses > 2)
        throw std::runtime_error("non-manifold edge on blank");
      edge.length = std::hypot(q.x - p.x, q.y - p.y);
      twiceArea += double(p.x) * q.y - double(p.y) * q.x;
    }
    area += std::abs(twiceArea) / 2;
  }

  double cut = 0;
  unsigned segments = 0;
  for (const auto &entry : edges) {
    if (entry.second.uses == 1) {
      cut += entry.second.length;
      ++segments;
    }
  }
  // The 120 x 200 mm slot adds two return cuts to a 400 x 300 mm blank.
  constexpr double stock = 0.4 * 0.3;
  std::cout << segments << " cuts, " << cut << " m travel, "
            << 100 * (stock - area) / stock << "% scrap\n";
  if (!(segments == 8 && std::abs(cut - 1.8) < 1e-5 &&
        std::abs(area - (stock - 0.12 * 0.2)) < 1e-6))
    throw std::runtime_error("tool path disagrees with the slotted outline");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Laser quote failed: " << error.what() << '\n';
  return 1;
}
