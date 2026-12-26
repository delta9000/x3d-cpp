// A string-art loom routes cord along the edges of a triangular relief.
// Find the shortest corner-to-corner run after the middle pin bends.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
namespace sdk = x3d::sdk;
int main() {
  auto board = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape><ElevationGrid xDimension="3" zDimension="3" xSpacing=".1" zSpacing=".1"
      height="0 0 0  0 0 0  0 .075 0">
   <FloatVertexAttribute containerField="attrib" numComponents="1" name="pinClearance"
      value="3 3 3 3 1 3 3 3 3">
     <MetadataDouble DEF="Cord" containerField="metadata" name="diameter"
        reference="urn:loom:mm" value="2"/>
   </FloatVertexAttribute>
  </ElevationGrid></Shape>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto diameter = sdk::readField<x3d::core::MFDouble>(
                            *board->scene().defs.at("Cord"), "value")
                            .value()
                            .at(0);
  auto id = board->fullSnapshot().added.at(0);
  const auto &mesh = *board->extractor().item(id).mesh;
  const auto &gap = mesh.vertexAttributes.at(0);
  if (gap.name != "pinClearance" || gap.components != 1 ||
      mesh.indices.size() != 24)
    return 1;
  auto run = [&](double mm) {
    std::array<double, 9> length;
    length.fill(std::numeric_limits<double>::infinity());
    length.front() = 0;
    for (int pass = 0; pass < 8; ++pass) {
      for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        for (int e = 0; e < 3; ++e) {
          auto i = mesh.indices[t + e], j = mesh.indices[t + (e + 1) % 3];
          if (std::min(gap.values.at(i), gap.values.at(j)) < mm)
            continue;
          auto p = mesh.positions.at(i), q = mesh.positions.at(j);
          auto &a = length.at(mesh.latticeIndex.at(i)),
               &b = length.at(mesh.latticeIndex.at(j));
          double d = std::hypot(p.x - q.x, p.y - q.y, p.z - q.z);
          a = std::min(a, b + d);
          b = std::min(b, a + d);
        }
      }
    }
    return 100 * length.back();
  };
  auto thin = run(1), detour = run(diameter);
  std::cout << "Thread " << thin << " cm, cord " << detour << " cm\n";
  return !(std::abs(thin - 20 * std::sqrt(2.)) < 1e-4 &&
           std::abs(detour - 20 - 10 * std::sqrt(2.)) < 1e-4 &&
           std::isinf(run(4)));
}
