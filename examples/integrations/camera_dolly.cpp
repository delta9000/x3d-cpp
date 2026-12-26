// Rehearse a six-second dolly shot at 24 fps. The carriage moves left at
// 1 m/s, panning past 180 degrees to keep a mark on the back wall in frame.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Both sets of pan keys describe the same four headings. The second
  // uses signed bearings from an encoder that wraps at half a turn.
  constexpr auto shot = R"(<X3D profile="Full" version="4.0"><Scene>
    <TimeSensor DEF="Take" cycleInterval="6"/>
    <PositionInterpolator DEF="Track" key="0 1" keyValue="3 1.5 0  -3 1.5 0"/>
    <SquadOrientationInterpolator DEF="Pan" key="0 .333333333 .666666667 1"
      keyValue="0 1 0 2.617993878  0 1 0 2.967059728  0 1 0 3.316125579  0 1 0 3.665191429"/>
    <SquadOrientationInterpolator DEF="Encoder" key="0 .333333333 .666666667 1"
      keyValue="0 1 0 2.617993878  0 1 0 2.967059728  0 1 0 -2.967059728  0 1 0 -2.617993878"/>
    <Transform DEF="Dolly">
      <Viewpoint DEF="Lens" position="0 0 0"/>
      <Transform DEF="Reference"><Shape><Box size=".1 .1 .1"/></Shape></Transform>
    </Transform>
    <ROUTE fromNode="Take" fromField="fraction_changed" toNode="Track" toField="set_fraction"/>
    <ROUTE fromNode="Take" fromField="fraction_changed" toNode="Pan" toField="set_fraction"/>
    <ROUTE fromNode="Take" fromField="fraction_changed" toNode="Encoder" toField="set_fraction"/>
    <ROUTE fromNode="Track" fromField="value_changed" toNode="Dolly" toField="set_translation"/>
    <ROUTE fromNode="Pan" fromField="value_changed" toNode="Lens" toField="set_orientation"/>
    <ROUTE fromNode="Encoder" fromField="value_changed" toNode="Reference" toField="set_rotation"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(shot, sdk::Encoding::XML));
  const auto &feed = session->extractor();
  const double wall = 3 * std::sqrt(3.0);
  double drift = 0, wrappedDrift = 0;

  for (int frame = 0; frame <= 144; ++frame) {
    const double t = frame / 24.;
    session->tick(t);
    const auto snapshot = session->fullSnapshot();
    if (snapshot.truncated || snapshot.added.size() != 1)
      throw std::runtime_error("missing reference head");
    const auto ray =
        sdk::cameraRay(feed.camera(), {0, 0, 1920, 1080}, 960, 540);
    const auto &head = feed.item(snapshot.added.front()).worldTransform;
    const auto axis = head.transformDirection({0, 0, -1});
    if (!(ray.direction.z > 0 && axis.z > 0))
      throw std::runtime_error("camera turned away from the wall");
    const double hit = ray.pointAt((wall - ray.origin.z) / ray.direction.z).x;
    const double raw = head.transformPoint({}).x + wall * axis.x / axis.z;

    // Equal angular steps about a single axis give a constant 10 deg/s pan.
    const double yaw = (10 * t - 30) * std::numbers::pi / 180;
    const double expected = 3 - t + wall * std::tan(yaw);
    if (!(std::abs(ray.origin.x - (3 - t)) < 1e-4 &&
          std::abs(hit - expected) < 1e-4 && std::isfinite(raw) &&
          (frame % 48 != 0 || std::abs(hit - raw) < 1e-4)))
      throw std::runtime_error("unexpected dolly position or pan");
    drift = std::max(drift, std::abs(hit));
    wrappedDrift = std::max(wrappedDrift, std::abs(raw));
  }
  std::cout << std::fixed << std::setprecision(3)
            << "Peak offset from wall mark over 145 samples, continuous pan "
            << drift << " m, wrapped bearings " << wrappedDrift << " m\n";
  if (!(drift < .12 && wrappedDrift > 1))
    throw std::runtime_error("unexpected framing margin");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Dolly rehearsal failed: " << error.what() << '\n';
  return 1;
}
