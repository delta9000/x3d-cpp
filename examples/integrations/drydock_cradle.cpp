// A surveyor steps aboard a cradle as it lifts and turns a hull, then
// steps onto a fixed catwalk. Preserve the boarding point through both binds.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;
int main() {
  auto dock = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo transitionType='"TELEPORT"'/>
  <Viewpoint DEF="Shore" position="3 1.6 0"/>
  <Transform DEF="Cradle">
    <Viewpoint DEF="Deck" position="0 1.6 0" jump="false"/>
  </Transform>
</Scene></X3D>)"));
  auto &ctx = dock->context();
  auto cradle = dock->scene().defs.at("Cradle");
  auto deck = dock->scene().defs.at("Deck");
  auto near = [&](SFVec3f expected) {
    const auto p = ctx.cameraWorldPosition();
    return std::hypot(p.x - expected.x, p.y - expected.y, p.z - expected.z) <
           .0001;
  };
  dock->tick(0);
  ctx.postEvent(deck.get(), "set_bind", true);
  dock->tick(1);
  if (ctx.boundViewpoint() != deck.get() || !near({3, 1.6f, 0}))
    return 1;
  ctx.postEvent(cradle.get(), "translation", SFVec3f{0, 4, 0});
  ctx.postEvent(cradle.get(), "rotation",
                x3d::core::SFRotation{0, 1, 0, 1.57079633f});
  dock->tick(2);
  if (!near({0, 5.6f, -3}))
    return 1;
  ctx.postEvent(deck.get(), "set_bind", false);
  dock->tick(3);
  if (ctx.boundViewpoint() != dock->scene().defs.at("Shore").get() ||
      !near({0, 5.6f, -3}))
    return 1;

  // Lowering the empty cradle must no longer transport the observer.
  ctx.postEvent(cradle.get(), "translation", SFVec3f{});
  dock->tick(4);
  const auto p = ctx.cameraWorldPosition();
  const auto f = ctx.cameraPose().transformDirection({0, 0, -1});
  std::cout << "Lift " << p.y - 1.6f << " m, horizontal displacement "
            << std::hypot(p.x - 3, p.z) << " m, forward X " << f.x << '\n';
  return !(near({0, 5.6f, -3}) && std::abs(f.x + 1) < .0001);
}
