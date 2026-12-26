// Audit a salt pan walkover. A collision-free brine patch in the model
// looks like ground to a visitor. Detect unsupported steps explicitly.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions opts;
  opts.interaction.navigation = true;
  auto pans = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo type='"WALK"' speed="1" avatarSize=".15 1.6 .25"/>
  <Viewpoint position="0 1.6 2"/>
  <Transform translation="0 -.5 2"><Shape><Box size="4 1 2"/></Shape></Transform>
  <Transform translation="0 -.4 0"><Shape><Box size="4 1.2 2"/></Shape></Transform>
  <Collision enabled="false">
    <Transform translation="0 -.1 -1.5"><Shape><Box size="4 .2 1"/></Shape></Transform>
  </Collision>
  <Transform translation="0 -.5 -3"><Shape><Box size="4 1 2"/></Shape></Transform>
</Scene></X3D>)"),
                                          opts);
  auto &ctx = pans->context();
  pans->tick(0);
  pans->navigation()->setMove(1, 0, 0);
  float crest = 0, unsupported = 0;
  int gaps = 0;
  // Half-step samples avoid shared faces at integer coordinates.
  for (int i = 0; i < 50; ++i) {
    pans->tick((i + .5) / 10);
    const auto eye = ctx.cameraWorldPosition();
    const sdk::Ray down{eye, {0, -1, 0}};
    const auto ground = ctx.collide(down, 3);
    if (ground.budgetExceeded)
      return 1;
    if (i == 20)
      crest = eye.y - 1.6f;
    if (!ground.hit) {
      const auto brine = ctx.pick(down);
      if (!brine.hit ||
          !(std::abs(brine.point.y) < .001 && std::abs(eye.y - 1.8) < .001))
        return 1;
      ++gaps;
      unsupported += .1f;
    }
  }
  const auto end = ctx.cameraWorldPosition();
  std::cout << "Bund rise " << crest << " m, unsupported " << unsupported
            << " m over " << gaps << " samples, final eye height " << end.y
            << " m\n";
  return !(gaps == 10 && std::abs(crest - .2f) < .001 &&
           std::abs(end.y - 1.6f) < .001 && std::abs(end.z + 2.95f) < .001);
}
