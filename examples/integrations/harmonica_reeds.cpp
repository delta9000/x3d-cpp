// Resume magnified views of a reed plate after checking a reference reed.
// The left lens inherits retention from its group, the right lens is ungrouped.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto bench = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo type='"EXAMINE"' transitionType='"TELEPORT"'/>
  <ViewpointGroup retainUserOffsets="true">
    <Viewpoint DEF="Left" position="-.01 0 .08" centerOfRotation="-.01 0 0"
      nearDistance=".001" fieldOfView=".489957326" retainUserOffsets="false"/>
  </ViewpointGroup>
  <Viewpoint DEF="Right" position=".01 0 .08" centerOfRotation=".01 0 0"
    nearDistance=".001" fieldOfView=".489957326" retainUserOffsets="false"/>
</Scene></X3D>)"),
                                           options);
  auto &ctx = bench->context();
  double time = 0;
  bench->tick(time);
  auto selectLens = [&](const char *lens) {
    ctx.postEvent(bench->scene().defs.at(lens).get(), "set_bind", true);
    bench->tick(++time);
  };
  auto span = [&] {
    // Intersect opposite sensor borders with the reed plane at z = 0.
    auto at = [&](float x) {
      const auto ray =
          sdk::cameraRay(ctx.cameraOf(nullptr), {0, 0, 800, 800}, x, 400);
      return ray.pointAt(-ray.origin.z / ray.direction.z).x;
    };
    return 1000 * (at(800) - at(0));
  };
  const float wide = span();
  for (int i = 0; i < 2; ++i) {
    bench->navigation()->zoom(std::log(2.f));
    bench->tick(++time);
    if (!(std::abs(span() - 20) < .001))
      return 1;
    selectLens(i == 0 ? "Right" : "Left");
  }
  const float left = span();
  selectLens("Right");
  const float right = span();
  std::cout << "Plate width visible initially " << wide
            << " mm, revisited left " << left << " mm and right " << right
            << " mm\n";
  return !(std::abs(wide - 40) < .001 && std::abs(left - 20) < .001 &&
           std::abs(right - 40) < .001);
}
