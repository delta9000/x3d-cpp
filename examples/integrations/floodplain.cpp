// Derive a stage-storage curve from a floodplain detention basin's terrain.
// Assume level water, connected inundation and vertical walls at both ends.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto basin = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Transform translation="0 118 0">
    <Shape>
      <ElevationGrid xDimension="7" zDimension="3" xSpacing="10" zSpacing="100"
                     height="4 2 0 0 0 2 4
                             4 2 0 0 0 2 4
                             4 2 0 0 0 2 4"/>
    </Shape>
  </Transform>
</Scene></X3D>)";

struct Sample {
  double x, z, depth;
};

struct Storage {
  double area = 0;
  double volume = 0;
};

// Clip to positive water depth. A triangle can leave at most four corners.
void accumulate(const std::array<Sample, 3> &triangle, Storage &total) {
  std::array<Sample, 4> wet{};
  std::size_t count = 0;
  auto a = triangle.back();
  for (auto b : triangle) {
    if ((a.depth > 0) != (b.depth > 0)) {
      const double t = a.depth / (a.depth - b.depth);
      wet[count++] = {std::lerp(a.x, b.x, t), std::lerp(a.z, b.z, t), 0};
    }
    if (b.depth > 0)
      wet[count++] = b;
    a = b;
  }

  // Triangulate the wet polygon in plan. Depth is linear on each triangle,
  // so its exact mean is the average of the three vertex depths.
  for (std::size_t i = 2; i < count; ++i) {
    const auto p = wet[0], q = wet[i - 1], r = wet[i];
    const double area =
        0.5 * std::abs((q.x - p.x) * (r.z - p.z) - (q.z - p.z) * (r.x - p.x));
    total.area += area;
    total.volume += area * (p.depth + q.depth + r.depth) / 3;
  }
}

Storage measure(const sdk::RenderItem &terrain, double stage) {
  const auto &mesh = *terrain.mesh;
  const auto sample = [&](std::size_t corner) {
    const auto p = terrain.worldTransform.transformPoint(
        mesh.positions.at(mesh.indices.at(corner)));
    return Sample{p.x, p.z, stage - p.y};
  };
  Storage total;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    accumulate({sample(i), sample(i + 1), sample(i + 2)}, total);
  return total;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(basin, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.added.size() != 1)
    throw std::runtime_error("expected one basin");
  const auto &terrain = session->extractor().item(snapshot.added.front());
  if (!terrain.mesh || terrain.mesh->topology != sdk::Topology::Triangles ||
      terrain.mesh->indices.size() != 24 * 3)
    throw std::runtime_error("expected 12 grid cells with two triangles each");

  // Independent check for this 200 m long basin with a 20 m floor and 5:1
  // banks. At positive depth h the width is 20 + 10h and section is 20h + 5h^2.
  std::cout << "stage_m,wet_area_m2,storage_m3\n";
  for (double stage : {117.0, 118.0, 119.5, 120.0, 122.0}) {
    const auto [area, volume] = measure(terrain, stage);
    std::cout << stage << ',' << area << ',' << volume << '\n';
    const double h = stage - 118;
    const double expectedArea = h > 0 ? 200 * (20 + 10 * h) : 0;
    const double expectedVolume = h > 0 ? 200 * h * (20 + 5 * h) : 0;
    if (!(std::abs(area - expectedArea) < 1e-6 &&
          std::abs(volume - expectedVolume) < 1e-6)) {
      std::cerr << "At stage " << stage << " m expected " << expectedArea
                << " m^2 and " << expectedVolume << " m^3\n";
      return 1;
    }
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Floodplain analysis failed: " << error.what() << '\n';
  return 1;
}
