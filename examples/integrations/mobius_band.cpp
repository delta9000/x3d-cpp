// Trace a Möbius strip's edge with a pen. A half twist exchanges the two
// sides of the starting cross-section, so one trip around the axis is short.
#include "Vec3.hpp"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

int main() try {
  constexpr int stations = 64; // Place the seam at 45 degrees.
  x3d::core::MFVec3f points;
  x3d::core::MFInt32 strip;
  for (int i = 0; i < stations; ++i) {
    const float u =
        2 * std::numbers::pi_v<float> * (i + stations / 8) / stations;
    for (float v : {-.25f, .25f}) {
      const float r = 2 + v * std::cos(u / 2);
      strip.push_back(static_cast<int>(points.size()));
      points.push_back({r * std::cos(u), r * std::sin(u), v * std::sin(u / 2)});
    }
  }
  strip.insert(strip.end(), {1, 0}); // Close in reverse order.
  sdk::SceneBuilder design;
  auto band = design.add("Shape").add("IndexedTriangleStripSet", "geometry");
  band.set("index", strip).set("solid", false);
  band.add("Coordinate", "coord").set("point", points);
  auto session = sdk::RuntimeSession::create(design.take());
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing band");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->solid || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 6 * stations || !mesh->hasNormals)
    throw std::runtime_error("expected two-sided strip triangles");

  // Generated normals are averaged at shared coordinates. Preserve the
  // direction of each triangle's edges to find the winding reversal.
  using Id = std::uint32_t;
  using Edge = std::pair<Id, Id>;
  std::map<Edge, std::vector<Id>> starts;
  x3d::core::MFVec3f seamNormals;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    for (int j = 0; j < 3; ++j) {
      const auto a = mesh->indices.at(i + j);
      const auto b = mesh->indices.at(i + (j + 1) % 3);
      const Id p = mesh->sourceCoordIndex.at(a),
               q = mesh->sourceCoordIndex.at(b);
      if (p == q ||
          !(vec::length(vec::sub(mesh->positions.at(a), points.at(p))) < 1e-6))
        throw std::runtime_error("bad strip corner");
      if (p == 0 && q == 1)
        seamNormals.push_back(mesh->normals.at(a));
      starts[std::minmax(p, q)].push_back(p);
    }
  }

  std::vector<std::vector<Id>> rim(points.size());
  for (const auto &[ends, from] : starts) {
    const auto [p, q] = ends;
    if (from.size() == 1) {
      rim.at(p).push_back(q);
      rim.at(q).push_back(p);
    } else if (from.size() != 2 ||
               ((from.front() == from.back()) != (ends == Edge{0, 1})))
      throw std::runtime_error("unexpected winding conflict");
  }
  Id previous = 0, current = 0;
  double angle = 0;
  std::size_t steps = 0;
  do {
    const auto &next = rim.at(current);
    if (++steps > points.size() || next.size() != 2)
      throw std::runtime_error("broken boundary");
    const Id target = next[0] == previous ? next[1] : next[0];
    const auto a = points.at(current), b = points.at(target);
    angle += std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y);
    previous = current;
    current = target;
  } while (current != 0);

  const double turns = std::abs(angle) / (2 * std::numbers::pi);
  if (steps != points.size() || !(std::abs(turns - 2) < 1e-5) ||
      seamNormals.size() != 2 ||
      !(vec::dot(seamNormals.front(), seamNormals.back()) > .999f))
    throw std::runtime_error("expected one boundary and a reversed seam");
  std::cout << steps << " boundary edges in one loop, " << turns
            << " turns, both seam faces run 0 to 1, smoothed normal dot "
            << vec::dot(seamNormals.front(), seamNormals.back()) << '\n';
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Band trace failed: " << e.what() << '\n';
  return 1;
}
