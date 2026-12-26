// A virtual glassworks uses an invisible stand-off around the furnace.
// Measure the empty space between the visitor and the visible door and
// count distinct approaches rather than ticks spent against the barrier.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto shop = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo type='"FLY"' speed="2" avatarSize=".2 1.6 .25"/>
  <Viewpoint position="0 0 5"/>
  <Collision DEF="Hearth" description="Furnace and stand-off">
    <Shape containerField="proxy"><Box size="4 4 5"/></Shape>
    <Shape DEF="Door"><Box size="2 2 2"/></Shape>
  </Collision>
</Scene></X3D>)"),
                                          options);
  auto &ctx = shop->context();
  auto hearth = shop->scene().defs.at("Hearth");
  std::vector<double> alarms;
  ctx.observe(hearth.get(), "collideTime",
              [&](const auto &event) { alarms.push_back(event.time); });
  shop->tick(0);
  auto fly = [&](double time, float command, bool expected) {
    shop->navigation()->setMove(command, 0, 0);
    shop->tick(time);
    const auto active = sdk::readField<bool>(*hearth, "isActive");
    return active && *active == expected;
  };
  if (!fly(1, 1, false) || !fly(1.5, 1, true) || !fly(2, 1, true))
    return 1;
  const auto eye = ctx.cameraWorldPosition();
  const sdk::Ray ray{eye, {0, 0, -1}};
  const auto door = ctx.pick(ray);
  const auto wall = ctx.collide(ray, 1);
  if (!door.hit || !wall.hit ||
      door.node != shop->scene().defs.at("Door").get())
    return 1;
  const float gap = wall.point.z - door.point.z;
  if (!fly(2.5, -1, false) || !fly(3.5, 1, true))
    return 1;
  std::cout << "Door " << eye.z - door.point.z << " m from eye, stand-off "
            << gap << " m, " << alarms.size() << " approaches\n";
  return !(std::abs(eye.z - 2.7f) < .001f && std::abs(gap - 1.5f) < .001f &&
           alarms == std::vector<double>{1.5, 3.5});
}
