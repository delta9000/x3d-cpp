// A mosaic conservator compares two loose tesserae. Magnify one stone,
// then request a view at an empty pixel near its upper edge.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions opts;
  opts.interaction.navigation = true;
  auto loupe = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo type='"LOOKAT"' transitionType='"TELEPORT"'/>
  <OrthoViewpoint DEF="Lens" position="0 0 .3" centerOfRotation="0 0 0"
     fieldOfView="-.05 -.05 .05 .05" nearDistance=".001" farDistance="1"/>
  <Transform translation="-.03 0 0"><Shape><Box size=".02 .02 .01"/></Shape></Transform>
  <Transform translation=".03 0 0"><Shape><Box size=".02 .02 .01"/></Shape></Transform>
</Scene></X3D>)"),
                                           opts);
  auto &ctx = loupe->context();
  const auto lens = loupe->scene().defs.at("Lens");
  loupe->tick(0);
  auto inspect = [&](double now, float x, float y, bool expectedHit,
                     float centre) {
    const auto ray =
        sdk::cameraRay(ctx.cameraOf(nullptr), {0, 0, 1000, 1000}, x, y);
    if (ctx.pick(ray).hit != expectedHit)
      return -1.f;
    ctx.setPointer(ray);
    ctx.setPointerPresent(true);
    loupe->navigation()->viewObject();
    loupe->tick(now);
    const auto pivot =
        sdk::readField<x3d::core::SFVec3f>(*lens, "centerOfRotation");
    const auto c = ctx.cameraOf(nullptr);
    if (!c.ortho || !pivot || !(std::abs(pivot->x - centre) < 1e-5))
      return -1.f;
    const auto edges = c.orthoBounds();
    return 1000 * (edges[2] - edges[0]);
  };
  // The square field spans the 3D box diagonal. 1000 pixels across
  // makes the numeric width in mm equal to the sampling pitch in microns.
  const float single = inspect(1, 800, 500, true, .03f);
  const float both = inspect(2, 500, 980, false, 0);
  std::cout << "Stone " << single << " um/px, empty click " << both
            << " um/px\n";
  return !(std::abs(single - 30) < .001 &&
           std::abs(both - std::hypot(80, 20, 10)) < .001);
}
