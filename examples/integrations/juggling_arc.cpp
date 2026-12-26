// A circus blocking tool flags throws above a 4.8 m projection screen.
// Import a Hermite arc and measure the error introduced by linear sampling.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace imp = sdk::importer;

int main() {
  imp::ImportScene act;
  act.roots = {0};
  auto &ball = act.nodes.emplace_back();
  ball.name = "Ball";
  ball.trs = imp::Trs{};
  ball.meshIndices = {0};
  auto &centre = act.meshes.emplace_back();
  centre.topology = imp::ImportMesh::Topology::Points;
  centre.positions = {{0, 0, 0}};
  imp::AnimationChannel arc;
  arc.path = imp::AnimationChannel::Path::Translation;
  arc.target = 0;
  arc.interpolation = imp::AnimationChannel::Interpolation::CubicSpline;
  arc.times = {0, 2};
  // Two keys, each with incoming velocity, position, outgoing velocity.
  arc.values = {0, 0, 0, 0, 0, 0, 1, 9.8f, 0, 1, -9.8f, 0, 2, 0, 0, 0, 0, 0};
  act.animations.push_back({"Pass", {arc}});
  for (int steps : {1, 4, 16}) {
    imp::EmitOptions options;
    options.samplesPerInterval = steps;
    imp::EmitReport report;
    auto session =
        sdk::RuntimeSession::create(imp::emitDocument(act, options, &report));
    if (report.routes != 2 || report.interpolators != 1)
      return 1;
    double error = 0, peak = 0;
    for (int tick = 0; tick < 64; ++tick) {
      double t = tick / 32.;
      session->tick(t);
      auto frame = session->fullSnapshot();
      if (frame.added.size() != 1)
        return 1;
      auto p = session->extractor()
                   .item(frame.added.front())
                   .worldTransform.transformPoint({});
      if (!(std::abs(p.x - t) < 1e-5))
        return 1;
      peak = std::max(peak, double(p.y));
      error = std::max(error, std::abs(p.y - 4.9 * t * (2 - t)));
    }
    // At the midpoint of a chord, the sag is g * interval^2 / 8.
    std::cout << steps << " intervals, " << peak << " m peak, " << error * 1000
              << " mm maximum error\n";
    if ((peak > 4.8) != (steps > 1) ||
        !(std::abs(error - 4.9 / (steps * steps)) < 1e-5))
      return 1;
  }
  return 0;
}
