// Calibrate the stops of a front-panel FM dial with a simulated pointer.
// A quarter turn covers the 20 MHz scale. Neutral is 98 MHz.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions opts;
  opts.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Group>
      <CylinderSensor DEF="Knob" description="Tune" enabled="true" axisRotation="1 0 0 1.57079633"
        diskAngle=".25" offset=".78539816" minAngle="0" maxAngle="1.57079633" autoOffset="false"/>
      <Transform rotation="1 0 0 1.57079633">
        <Shape><Cylinder radius=".025" height=".02"/></Shape>
      </Transform>
    </Group>
    <Transform DEF="Needle" rotation="0 0 1 .78539816"/>
    <ROUTE fromNode="Knob" fromField="rotation_changed" toNode="Needle" toField="set_rotation"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      opts);
  session->tick(0);
  auto &ctx = session->context();
  auto knob = session->scene().defs.at("Knob");
  auto needle = session->scene().defs.at("Needle");
  ctx.setPointerPresent(true);
  double time = 0;
  auto move = [&](double degrees, bool down) {
    double a = degrees * std::numbers::pi / 180;
    ctx.setPointer({{float(.02 * std::cos(a)), float(.02 * std::sin(a)), .2f},
                    {0, 0, -1}});
    ctx.setPointerButton(down);
    session->tick(time += .1);
    return sdk::readField<bool>(*knob, "isActive").value() == down;
  };
  auto tune = [&](double degrees, double expected) {
    if (!move(degrees, true))
      return false;
    auto axis =
        ctx.worldTransformAny(needle.get()).transformDirection({1, 0, 0});
    double mhz = 88 + 40 * std::atan2(axis.y, axis.x) / std::numbers::pi;
    std::cout << degrees << " deg relative, " << mhz << " MHz\n";
    return std::abs(mhz - expected) < .001;
  };
  if (!move(0, true) || !tune(22.5, 103) || !tune(80, 108) || !move(80, false))
    return 1;
  // The next grip has a fresh reference even after a previous hard stop.
  return !move(0, true) || !tune(-22.5, 93) || !tune(-70, 88) ||
         !move(-70, false);
}
