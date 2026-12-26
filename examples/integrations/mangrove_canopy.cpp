// Space virtual canopy photographs 1.5 m apart on two passes over
// mangroves. A GeoViewpoint changes speed and draw distance with altitude.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto forest = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo type='"FLY"' speed="3" avatarSize=".4 1.6 .4"
      visibilityLimit="60" transitionType='"TELEPORT"'/>
  <GeoViewpoint DEF="Creek" description="Creek pass" position="0 0 5"
       speedFactor="1.5" geoSystem='"GD" "WE"'>
    <GeoOrigin DEF="Datum" containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
  </GeoViewpoint>
  <GeoViewpoint DEF="Crown" description="Canopy pass" position="0 0 80"
       speedFactor="1.5" geoSystem='"GD" "WE"' jump="true">
    <GeoOrigin USE="Datum" containerField="geoOrigin"/>
  </GeoViewpoint>
</Scene></X3D>)"),
                                            options);
  auto &ctx = forest->context();
  forest->tick(0);
  double now = 0;
  auto pass = [&](float altitude, double interval, float limit) {
    const auto first = ctx.cameraWorldPosition();
    const auto clip = ctx.cameraOf(nullptr);
    if (!(std::abs(first.y - altitude) < .01 &&
          std::abs(clip.farPlane - limit) < .01))
      return false;
    forest->navigation()->setMove(0, 1, 0);
    for (int i = 1; i <= 4; ++i) {
      now += interval;
      forest->tick(now);
      if (!(std::abs(ctx.cameraWorldPosition().x - first.x - 1.5 * i) < .01))
        return false;
    }
    forest->navigation()->setMove(0, 0, 0);
    const auto distance = ctx.cameraWorldPosition().x - first.x;
    std::cout << first.y << " m altitude, " << distance / (4 * interval)
              << " m/s at " << 1 / interval << " Hz, far clip " << clip.farPlane
              << " m\n";
    return std::abs(ctx.cameraOf(nullptr).farPlane - limit) < .01;
  };
  // Below 10 m the speed multiplier bottoms out at one.
  if (!pass(5, 1, 60))
    return 1;
  const auto high = forest->scene().defs.at("Crown");
  ctx.postEvent(high.get(), "set_bind", true);
  forest->tick(++now);
  if (!pass(80, .125, 480))
    return 1;
  ctx.postEvent(high.get(), "set_bind", false);
  forest->tick(++now);
  return !(std::abs(ctx.cameraOf(nullptr).farPlane - 60) < .01);
}
