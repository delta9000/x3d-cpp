// Measure a drumhead's displacement at two fixed probes. An animated
// four-facet membrane is stretched across a 400 mm diamond frame.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="0 1 0" scale=".001 .001 .001">
      <Shape><IndexedTriangleSet index="0 2 1  0 3 2  0 4 3  0 1 4">
        <Coordinate DEF="Head" point="0 0 0  200 0 0  0 0 200  -200 0 0  0 0 -200"/>
      </IndexedTriangleSet></Shape>
    </Transform>
    <CoordinateInterpolator DEF="Beat" key="0 .5 1"
      keyValue="0 0 0    200 0 0  0 0 200  -200 0 0  0 0 -200
                0 -12 0  200 0 0  0 0 200  -200 0 0  0 0 -200
                0 4 0    200 0 0  0 0 200  -200 0 0  0 0 -200"/>
    <ROUTE fromNode="Beat" fromField="value_changed" toNode="Head" toField="set_point"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &ctx = session->context();
  auto beat = session->scene().defs.at("Beat");
  auto sample = [&](float phase, double central) {
    if (ctx.postEvent(beat.get(), "set_fraction", phase) !=
        sdk::FieldWriteResult::Ok)
      return false;
    session->tick(.01 * phase);
    auto probe = [&](float x) {
      return ctx.pick({{x, 1.2f, .05f}, {0, -1, 0}});
    };
    // At z = 50 mm the rim lies at x = 150 mm. The two probes sit
    // halfway and one quarter of the way from the rim toward the centre.
    auto inner = probe(.05f), outer = probe(.1f);
    if (!inner.hit || !outer.hit || inner.budgetExceeded ||
        outer.budgetExceeded || probe(.16f).hit)
      return false;
    double a = 1000 * (inner.point.y - 1), b = 1000 * (outer.point.y - 1);
    std::cout << phase * 10 << " ms, inner " << a << " mm, outer " << b
              << " mm\n";
    return std::abs(a - central / 2) < .001 &&
           std::abs(b - central / 4) < .001 &&
           std::abs(inner.barycentric.x - .5) < .0001 &&
           std::abs(outer.barycentric.x - .25) < .0001;
  };
  return !sample(0, 0) || !sample(.25f, -6) || !sample(.5f, -12) ||
         !sample(1, 4);
}
