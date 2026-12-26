// A head-steered virtual periscope identifies a submerged observation buoy.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <utility>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;
int main() {
  auto bay = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform translation="4 1 0"><Shape DEF="Buoy"><Sphere radius=".5"/></Shape></Transform>
      <Transform translation="0 1 -2"><Shape DEF="Pier"><Box/></Shape></Transform>
    </Scene></X3D>)",
                                sdk::Encoding::XML);
  auto head = std::make_shared<ext::TrackedDeviceSensor>();
  bay.scene.addRootNode(head);
  auto view = sdk::RuntimeSession::create(std::move(bay));
  auto input = ext::installCaveInput(view->scene(), view->context());
  constexpr auto turn = std::numbers::pi_v<float> / 2;
  ext::RoomFrame frame;
  frame.valid = true;
  // A quarter turn of the room frame puts world +X straight ahead.
  frame.roomFromWorld = sdk::Mat4::rotation({0, 1, 0, turn});
  frame.devices.push_back({"HEAD", true, {{0, 1, 0}}, {true}, {1, 1}});
  input->submit(frame);
  view->tick(1);
  if (!head->getIsActive() || !head->getButtons_changed().empty() ||
      head->getJoystick_changed() != x3d::core::SFVec2f{0, 0})
    return 1;
  auto sight = [&](auto rotation) {
    const auto direction =
        sdk::Mat4::rotation(rotation).transformDirection({0, 0, -1});
    return view->context().pick({head->getPosition_changed(), direction});
  };
  const auto target = sight(head->getOrientation_changed());
  const auto uncorrected = sight(head->getRoomOrientation_changed());
  if (!target.hit || !uncorrected.hit)
    return 1;
  std::cout << target.node->getDEF() << " at " << target.distance
            << " m, room axis sees " << uncorrected.node->getDEF() << " at "
            << uncorrected.distance << " m\n";
  return !(target.node == view->scene().resolve("Buoy").get() &&
           uncorrected.node == view->scene().resolve("Pier").get() &&
           std::abs(target.distance - 3.5) < 1e-4 &&
           std::abs(uncorrected.distance - 1) < 1e-4);
}
