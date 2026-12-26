// Sample a triangular rain sail over four cafe tables. A low picking
// budget may turn a rain check into a bounding-box approximation.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><TriangleSet solid="false">
      <Coordinate point="0 3 0  0 3 4  4 2 0"/>
    </TriangleSet></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  auto &ctx = session->context();
  auto sample = [&](size_t limit) {
    ctx.setPickMeshLimit(limit);
    int warnings = 0;
    std::array<int, 2> counts{}; // All intersections, confirmed triangles.
    for (float x : {.5f, 2.5f}) {
      for (float z : {.5f, 2.5f}) {
        auto hit = ctx.pick({{x, 0, z}, {0, 1, 0}});
        warnings += hit.budgetExceeded;
        counts[0] += hit.hit;
        bool cloth = hit.hit && hit.triangleIndex != UINT32_MAX;
        counts[1] += cloth;
        // The cloth slopes 250 mm per metre of x.
        if ((cloth &&
             !(x + z < 4 && std::abs(hit.distance - (3 - x / 4)) < .0001)) ||
            (limit == 64 && (hit.budgetExceeded || cloth != (x + z < 4))))
          return std::array{-1, -1};
      }
    }
    std::cout << limit << " position budget, " << counts[0] << " hits, "
              << counts[1] << " confirmed tables, " << warnings
              << " budget warnings\n";
    return counts;
  };
  auto preview = sample(1), full = sample(64);
  return preview != std::array{4, 0} || full != std::array{3, 3};
}
