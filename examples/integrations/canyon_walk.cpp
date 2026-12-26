// Replay a hiker's controls at a rockfall. Check the clearance on the
// bypass and the distance travelled before stopping for a photograph.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
constexpr auto canyon = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <NavigationInfo type='"WALK"' speed="2" avatarSize="0.3 1.7 0.25"/>
  <Viewpoint position="0 1.7 0"/>
  <Transform translation="0 -0.5 -4">
    <Shape><Box size="4 1 12"/></Shape>
  </Transform>
  <Transform translation="-2.5 3 -4">
    <Shape DEF="Cliff"><Box size="1 6 12"/></Shape>
  </Transform>
  <Transform translation="2.5 3 -4"><Shape USE="Cliff"/></Transform>
  <Transform translation="0 1.5 -4.5">
    <Shape><Box size="2 3 1"/></Shape>
  </Transform>
</Scene></X3D>)";
}

int main() try {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto walk = sdk::RuntimeSession::create(sdk::parseDocument(canyon), options);
  auto &ctx = walk->context();
  const auto &nav = walk->navigation();
  walk->tick(0);
  const auto state = walk->navigationState();
  if (!nav || nav->activeMode() != sdk::NavigationMode::Walk ||
      state.offered != sdk::navigationModeBit(sdk::NavigationMode::Walk))
    throw std::runtime_error("WALK unavailable");

  auto previous = ctx.cameraWorldPosition();
  double length = 0;
  auto sample = [&](double time, float x, float distance) {
    walk->tick(time);
    const auto p = ctx.cameraWorldPosition();
    if (!(std::hypot(p.x - x, p.y - 1.7f, p.z + distance) < 0.002f))
      throw std::runtime_error("hiker off route");
    length += std::hypot(p.x - previous.x, p.z - previous.z);
    previous = p;
  };

  ctx.keys().setKey(sdk::NavigationSystem::kKeyForward, true);
  sample(1, 0, 2);
  sample(2, 0, 3.7f); // front of the rock at 4 m, avatar radius 30 cm
  sample(3, 0, 3.7f); // continuing to push must not tunnel through
  ctx.keys().setKey(sdk::NavigationSystem::kKeyForward, false);
  const float standOff = 4 + previous.z;

  nav->setMove(0, 1, 0);
  sample(3.75, 1.5f, 3.7f);
  nav->setMove(1, 0, 0);
  nav->setSpeedScale(0.5f);
  sample(4.75, 1.5f, 4.7f);
  const float margin =
      std::min(previous.x - 1, 2 - previous.x) - state.avatarSize[0];
  // A zero speed scale is ignored. Release the stick to stop.
  nav->setSpeedScale(0);
  sample(5.75, 1.5f, 5.7f);
  nav->setMove(0, 0, 0);
  sample(6.75, 1.5f, 5.7f);
  if (!(std::abs(length - 7.2) < 0.003 && std::abs(margin - 0.2f) < 0.002f))
    throw std::runtime_error("unexpected bypass length or clearance");
  std::cout << "Rockfall stop " << standOff << " m from face, bypass clearance "
            << margin << " m, walked " << length << " m for " << -previous.z
            << " m downstream\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 1;
}
