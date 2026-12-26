// Count auction gavel strikes. A tracked point at the hammer face can
// enter the sounding block's detection zone without touching the block.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto rostrum = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform DEF="Tip" translation="2 .98 -1.012"/>
  <Transform translation="2 .9 -1" rotation="0 1 0 1.57079633">
    <Transform translation="0 -.02 0">
      <Shape><Cylinder radius=".07" height=".04"/></Shape>
    </Transform>
    <TransformSensor DEF="Zone" center="0 .01 0" size=".08 .022 .08">
      <Transform USE="Tip" containerField="targetObject"/>
    </TransformSensor>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(rostrum, sdk::Encoding::XML));
  const auto tip = session->scene().defs.at("Tip");
  const auto zone = session->scene().defs.at("Zone");
  session->tick(0);
  int approaches = 0, strikes = 0;
  bool inside = false, struck = false;
  double lastStrike = 0;
  const auto sample = [&](double time, float worldY, bool expected) {
    if (session->context().postEvent(tip.get(), "set_translation",
                                     x3d::core::SFVec3f{2, worldY, -1.012f}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("hammer pose rejected");
    session->tick(time);
    const bool active = sdk::readField<bool>(*zone, "isActive").value();
    if (active != expected)
      throw std::runtime_error("unexpected approach state");
    if (active && !inside) {
      ++approaches;
      struck = false;
    }
    inside = active;
    if (!active)
      return;

    // The block is turned 90 degrees. World -Z is local +X. The reported
    // height is relative to the top of the block, 10 mm below Zone.center.
    const auto local =
        sdk::readField<x3d::core::SFVec3f>(*zone, "position_changed").value();
    if (!(std::abs(local.x - .012) < .00001 && std::abs(local.z) < .00001 &&
          std::abs(local.y - (worldY - .9)) < .00001))
      throw std::runtime_error("incorrect hammer pose in block coordinates");
    const double gap = local.y * 1000;
    std::cout << time << " s, face gap " << std::lround(gap) << " mm\n";
    if (gap <= .5 && !struck) {
      ++strikes;
      lastStrike = time;
      struck = true;
    }
  };
  sample(.05, .915f, true); // Practice stroke stops 15 mm short.
  sample(.10, .960f, false);
  sample(.15, .918f, true);
  sample(.20, .900f, true);
  sample(.25, .900f, true); // Held against the block.
  sample(.30, .935f, false);
  const auto enter = sdk::readField<double>(*zone, "enterTime").value();
  const auto exit = sdk::readField<double>(*zone, "exitTime").value();
  std::cout << approaches << " approaches, " << strikes << " strike at "
            << lastStrike << " s, final approach " << (exit - enter) * 1000
            << " ms\n";
  if (approaches != 2 || strikes != 1 || lastStrike != .20 ||
      !(std::abs(enter - .15) < 1e-6 && std::abs(exit - .30) < 1e-6))
    throw std::runtime_error("incorrect strike log");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Gavel tracking failed: " << error.what() << '\n';
  return 1;
}
