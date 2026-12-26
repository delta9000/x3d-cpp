// Sweep between judging positions while a dressage replay is frozen.
// The scoring clock and every recorded event must stay on the held frame.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;
int main() {
  auto ring = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <TimeSensor DEF="Clock" cycleInterval="60" loop="true"/>
  <NavigationInfo DEF="Track" transitionType='"LINEAR"' transitionTime="3"/>
  <Viewpoint position="-6 2 15"/>
  <Viewpoint DEF="East" position="6 2 15"/>
  <ProximitySensor DEF="Centre" center="0 2 15" size="3 2 2"
      description="Centreline judging window"/>
</Scene></X3D>)"));
  auto &ctx = ring->context();
  const auto &nodes = ring->scene().defs;
  std::vector<double> times;
  auto record = [&](const auto &e) { times.push_back(e.time); };
  ctx.observe(nodes.at("Centre").get(), "enterTime", record);
  ctx.observe(nodes.at("Centre").get(), "exitTime", record);
  ctx.observe(nodes.at("Track").get(), "transitionComplete", record);
  ring->tick(0);
  ctx.postEvent(nodes.at("East").get(), "set_bind", true);
  ring->tick(15);
  const auto start = ctx.cameraWorldPosition();
  for (int i = 0; i <= 6; ++i) {
    if (i)
      ctx.advanceViewer(.5);
    ring->tick(15);
    const auto p = ctx.cameraWorldPosition();
    const auto active = sdk::readField<bool>(*nodes.at("Centre"), "isActive");
    const auto fraction =
        sdk::readField<float>(*nodes.at("Clock"), "fraction_changed");
    if (!(std::abs(p.x - (-6 + 2 * i)) < .001 && active &&
          *active == (i == 3) && fraction && std::abs(*fraction - .25) < .001))
      return 1;
  }
  if (times != std::vector<double>{15, 15, 15})
    return 1;
  const auto span = ctx.cameraWorldPosition().x - start.x;
  std::cout << "Judges " << span << " m apart, sweep " << span / 3 << " m/s, "
            << times.size() << " events at replay time " << times.back()
            << " s\n";
  return 0;
}
