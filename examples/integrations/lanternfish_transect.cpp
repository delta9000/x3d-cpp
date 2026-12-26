// Count lanternfish in a video depth gate. A dedicated dark camera
// suppresses the headlight and clips the foreground and background.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto tow = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo DEF="Search" headlight="true" visibilityLimit="40"
    transitionType='"TELEPORT"'/>
  <Viewpoint DEF="Wide" position="0 0 0"/>
  <Viewpoint DEF="Dark" position="0 0 0" nearDistance="2" farDistance="10">
    <NavigationInfo DEF="Survey" containerField="navigationInfo"
       headlight="false" visibilityLimit="24" transitionType='"TELEPORT"'/>
  </Viewpoint>
</Scene></X3D>)"));
  auto &ctx = tow->context();
  auto &feed = tow->extractor();
  const auto &nodes = tow->scene().defs;
  auto count = [&](double now, bool lit, float near, float far) {
    tow->tick(now);
    const auto c = feed.camera();
    const auto layers = feed.layers();
    if (layers.size() != 1 || layers.front().headlight != lit ||
        !c.farLimited ||
        !(std::abs(c.nearPlane - near) < 1e-5 &&
          std::abs(c.farPlane - far) < 1e-5))
      return -1;
    // Reverse Z uses the interval [0,1]. All targets lie on the central ray.
    const auto m = sdk::reverseProjection(c, 1);
    int fish = 0;
    for (float depth : std::array{1.f, 3.f, 7.f, 12.f, 23.f, 28.f, 42.f}) {
      const float z = (m.m[14] - depth * m.m[10]) / depth;
      fish += z >= 0 && z <= 1;
    }
    std::cout << (lit ? "Search" : "Dark") << " gate " << c.nearPlane << " to "
              << c.farPlane << " m, " << fish << " fish\n";
    return fish;
  };
  auto dark = nodes.at("Dark");
  if (count(0, true, .125f, 40) != 6)
    return 1;
  ctx.postEvent(dark.get(), "set_bind", true);
  if (count(1, false, 2, 10) != 2 ||
      ctx.boundNavigationInfo() != nodes.at("Survey").get())
    return 1;
  // Removing only the far override restores the survey's limit.
  ctx.postEvent(dark.get(), "farDistance", -1.f);
  if (count(2, false, 2, 24) != 4)
    return 1;
  ctx.postEvent(dark.get(), "set_bind", false);
  return !(count(3, true, .125f, 40) == 6 &&
           ctx.boundNavigationInfo() == nodes.at("Search").get());
}
