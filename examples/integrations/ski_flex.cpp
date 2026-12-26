// Compare a ski under a test load with two unloaded references and a
// flat calibration profile. All four are instances of one imported mesh.
#include "x3d/sdk.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <utility>

namespace sdk = x3d::sdk;
namespace imp = sdk::importer;

int main() {
  imp::ImportScene bench;
  auto &ski = bench.meshes.emplace_back();
  ski.name = "Camber";
  ski.topology = imp::ImportMesh::Topology::Lines;
  ski.positions = {{-.9f, 0, 0}, {0, 0, 0}, {.9f, 0, 0}};
  ski.indices = {0, 1, 1, 2};
  ski.morphTargets.emplace_back().positions = {{}, {0, .012f, 0}, {}};
  ski.morphWeights = {.5f};
  for (int lane = 0; lane < 4; ++lane) {
    auto &mount = bench.nodes.emplace_back();
    mount.localTransform.m[14] = float(lane);
    mount.meshIndices = {0};
    if (lane == 2)
      mount.morphWeights = {0};
    bench.roots.push_back(lane);
  }
  imp::AnimationChannel bend;
  bend.path = imp::AnimationChannel::Path::Weights;
  bend.target = 3;
  bend.times = {0, 1, 2};
  bend.values = {.5f, -.5f, .5f};
  bench.animations.push_back({"Flex", {bend}});

  imp::EmitReport report;
  auto assembly = imp::emitDocument(bench, {}, &report);
  if (report.shapes != 3 || report.interpolators != 1)
    return 1;
  auto rig = sdk::RuntimeSession::create(std::move(assembly));
  for (double time : {0., .5, 1., 1.5}) {
    rig->tick(time);
    auto frame = rig->fullSnapshot();
    if (frame.added.size() != 4)
      return 1;
    std::array<double, 4> rise{100, 100, 100, 100};
    for (auto id : frame.added) {
      const auto &item = rig->extractor().item(id);
      if (!item.mesh)
        return 1;
      for (auto p : item.mesh->positions) {
        auto station = item.worldTransform.transformPoint(p);
        if (station.x == 0)
          rise.at(std::lround(station.z)) = station.y * 1000;
        else if (station.y != 0)
          return 1;
      }
    }
    double expected = 12 * std::abs(time - 1) - 6;
    std::cout << time << " s, centre " << rise[3] << " mm, deflection "
              << rise[0] - rise[3] << " mm\n";
    if (!(std::abs(rise[0] - 6) < 1e-4 && rise[0] == rise[1] && rise[2] == 0 &&
          std::abs(rise[3] - expected) < 1e-4))
      return 1;
  }
  return 0;
}
