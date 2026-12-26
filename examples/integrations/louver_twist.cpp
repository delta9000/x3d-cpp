// Check whether a quarter-twist ventilation blade clears its housing.
// The rectangular section is 200 by 24 mm. The shaft runs along Y.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

double clearance(bool samplePeak) {
  std::string stations =
      samplePeak ? "0 0 0  0 .076 0  0 .5 0  0 1 0" : "0 0 0  0 .5 0  0 1 0";
  std::string extra = samplePeak ? "0 1 0 .119428926 " : "";
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Extrusion DEF="Blade" solid="false" ccw="false" convex="true"
      creaseAngle=".04" spine=")" + stations +
                                    R"(" orientation="0 1 0 0  )" + extra +
                                    R"(0 1 0 .78539816  0 1 0 1.57079633"
      crossSection=".1 .012  -.1 .012  -.1 -.012  .1 -.012  .1 .012"/>
    </Shape></Scene></X3D>)",
                                sdk::Encoding::XML);
  const auto mesh = x3d::runtime::extract::buildLocalMesh(
      doc.scene.defs.at("Blade").get(), x3d::runtime::geo::builtinProjection());
  if (mesh.positions.empty() || mesh.ccw || mesh.solid)
    throw std::runtime_error("missing double sided blade");
  double reach = 0, at = 0;
  for (auto p : mesh.positions) {
    if (std::abs(p.x) > reach) {
      reach = std::abs(p.x);
      at = p.y;
    }
  }
  double gap = 100.4 - 1000 * reach;
  std::cout << "Blade at " << at * 1000 << " mm, clearance " << gap << " mm\n";
  return gap;
}

int main() {
  // The outer corner reaches maximum X at atan(12/100), between stations.
  double coarse = clearance(false), fine = clearance(true);
  double expected = 100.4 - std::hypot(100., 12.);
  return std::abs(coarse - .4) < 1e-4 && fine < 0 &&
                 std::abs(fine - expected) < 1e-4
             ? 0
             : 1;
}
