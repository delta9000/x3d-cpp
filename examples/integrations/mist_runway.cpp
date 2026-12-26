// Score a flight simulator's runway cue in a night mist. The capture uses
// linear red-channel contrast over black and a frontal light.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  // Each strip owns a copy of the shared edge to keep the colors separate.
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape><IndexedTriangleStripSet DEF="Bands" ccw="true" solid="false"
    index="0 1 2 3 4 5 -1  6 7 8 9 10 11" colorPerVertex="false" normalPerVertex="false">
    <Coordinate point="0 0 0  1 0 0  0 20 0  1 20 0  0 40 0  1 40 0  1 0 0  2 0 0  1 20 0  2 20 0  1 40 0  2 40 0"/>
    <Color color="1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1  .5 0 0 .5 0 0 .5 0 0 .5 0 0 .5 0 0 .5 0 0"/>
    <Normal vector="0 0 1 0 0 1 0 0 1 0 0 1  0 0 1 0 0 1 0 0 1 0 0 1"/>
    <FogCoordinate depth=".1 .1 .4 .4 .8 .8 .1 .1 .4 .4 .8 .8"/>
    <TextureCoordinate mapping="distance" point="0 0 .5 0 0 .5 .5 .5 0 1 .5 1 .5 0 1 0 .5 .5 1 .5 .5 1 1 1"/>
  </IndexedTriangleStripSet></Shape>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  const auto mesh = x3d::runtime::extract::buildLocalMesh(
      doc.scene.defs.at("Bands").get(), x3d::runtime::geo::builtinProjection());
  if (mesh.indices.size() != 24 || mesh.solid)
    throw std::runtime_error("missing runway bands");
  auto range = [&](double threshold) {
    std::array<double, 2> last{-1, -1};
    auto signal = [&](auto j) {
      return mesh.colors.at(j).r * mesh.normals.at(j).z *
             (1. - mesh.fogDepths.at(j));
    };
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
      for (int k = 0; k < 3; ++k) {
        auto a = mesh.indices.at(i + k), b = mesh.indices.at(i + (k + 1) % 3);
        double y = 40 * mesh.texcoords.at(a).y, z = 40 * mesh.texcoords.at(b).y;
        const auto band = mesh.colors.at(a).g == 0;
        if (mesh.colors.at(a) != mesh.colors.at(b))
          throw std::runtime_error("mixed band");
        if (y > z) {
          std::swap(a, b);
          std::swap(y, z);
        }
        if (signal(a) < threshold)
          continue;
        // A linear threshold contour reaches its extreme on an edge.
        if (signal(b) >= threshold)
          y = z;
        else if (y < z)
          y += (z - y) * (signal(a) - threshold) / (signal(a) - signal(b));
        last[band] = std::max(last[band], y);
      }
    }
    std::cout << "Contrast " << threshold << ", white " << last[0] << " m, red "
              << last[1] << " m (-1 hidden)\n";
    return last;
  };
  const auto normal = range(.25), strict = range(.6);
  return std::abs(normal[0] - 37.5) < .001 && std::abs(normal[1] - 25) < .001 &&
                 std::abs(strict[0] - 20) < .001 && strict[1] == -1
             ? 0
             : 1;
}
