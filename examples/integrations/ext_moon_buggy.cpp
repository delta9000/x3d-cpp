// Integrate a simulator throttle for quarter-second intervals. The first
// button engages drive. A host timeout must explicitly cancel stale input.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <utility>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

int main() {
  sdk::X3DDocument track;
  auto stick = std::make_shared<ext::TrackedDeviceSensor>();
  stick->setDevice("Pilot");
  track.scene.addRootNode(stick);
  auto buggy = sdk::RuntimeSession::create(std::move(track));
  auto input = ext::installCaveInput(buggy->scene(), buggy->context());
  ext::RoomFrame frame;
  frame.valid = true;
  frame.devices.push_back({"Pilot", true, {}, {true}, {0, 1.3f}});
  double travel = 0;
  auto step = [&](double now) {
    buggy->tick(now);
    const auto &buttons = stick->getButtons_changed();
    if (!buttons.empty() && buttons.front())
      travel +=
          0.25 * 4.0 * stick->getJoystick_changed().y; // 4 m/s at full travel
  };
  input->submit(frame);
  step(.25);
  if (stick->getJoystick_changed().y != 1)
    return 1;
  step(.50); // No submission. The system holds the last controls.
  const double forward = travel;
  frame.devices.front().valid = false;
  input->submit(frame);
  step(.75);
  if (stick->getIsActive() || stick->getJoystick_changed().y != 0 ||
      stick->getButtons_changed() != x3d::core::MFBool{false} ||
      travel != forward)
    return 1;
  frame.devices.front().valid = true;
  frame.devices.front().joystick.y = -.5f;
  input->submit(frame);
  step(1);
  std::cout << "Forward " << forward << " m, after reversing " << travel
            << " m\n";
  return !(forward == 2 && travel == 1.5 && stick->getIsActive() &&
           input->warnings().empty());
}
