// Track a guide star near the celestial pole. A rotating camera must
// return the star to its original pixel after it leaves the detector.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Tangent plane in arcseconds. A quarter of a sidereal day is about
  // 21541 seconds. The detector is twice as wide as it is high.
  constexpr auto sky = R"(<X3D profile="Immersive" version="4.0">
  <head><component name="Navigation" level="3"/></head>
  <Scene>
    <OrthoViewpoint DEF="Detector" fieldOfView="-30 -30 30 30"/>
    <Transform DEF="Sky">
      <Transform translation="40 0 0">
        <Shape><Sphere radius="0.1"/></Shape>
        <VisibilitySensor DEF="Guide" size="0.2 0.2 0.2"/>
      </Transform>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="21541"/>
    <OrientationInterpolator DEF="Pole" key="0 1"
        keyValue="0 0 1 0   0 0 1 1.570796327"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Pole" toField="set_fraction"/>
    <ROUTE fromNode="Pole" fromField="value_changed" toNode="Sky" toField="set_rotation"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(sky, sdk::Encoding::XML));
  auto &ctx = session->context();
  ctx.setSurface({1200, 600});
  auto *detector = session->scene().defs.at("Detector").get();
  auto *guide = session->scene().defs.at("Guide").get();

  std::cout << std::fixed << std::setprecision(2);
  for (int hour = 0; hour <= 6; ++hour) {
    const double roll = hour * std::numbers::pi / 12;
    const bool tracking = hour >= 5;
    if (tracking && ctx.writeField(detector, "orientation",
                                   x3d::core::SFRotation{
                                       0, 0, 1, static_cast<float>(roll)}) !=
                        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("camera roll rejected");
    session->tick(hour * 21541.0 / 6);
    const auto frame = session->fullSnapshot();
    const auto &feed = session->extractor();
    const auto camera = feed.camera();
    if (!camera.ortho || frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing detector or guide star");

    // Project the actual placement with the detector aspect ratio.
    const auto world = feed.item(frame.added.front()).worldTransform;
    const auto star = world.transformPoint({0, 0, 0});
    const auto clip = sdk::projection(camera, 2) * camera.viewMatrix;
    const auto p = clip.transformPoint(star);
    const double x = 600 * (p.x + 1), y = 300 * (p.y + 1);
    const auto visible = sdk::readField<bool>(*guide, "isActive");
    if (!visible)
      throw std::runtime_error("unreadable guide sensor");
    std::cout << hour << " sidereal h " << (tracking ? "tracking" : "fixed")
              << " (" << x << ", " << y << ") px "
              << (*visible ? "in frame" : "lost") << '\n';

    // At 10 pixels per arcsecond the star should trace a 400 px arc.
    // Check sky motion separately so a stalled clock cannot fake a lock.
    const double offset = tracking ? 0 : roll;
    if (!(std::hypot(star.x - 40 * std::cos(roll),
                     star.y - 40 * std::sin(roll)) < 0.001 &&
          std::hypot(x - 600 - 400 * std::cos(offset),
                     y - 300 - 400 * std::sin(offset)) < 0.01))
      throw std::runtime_error("guide star drifted from predicted position");
    if (*visible != (hour != 4))
      throw std::runtime_error("sensor disagrees with detector coverage");
  }
  // Transition times are observation times. Exit is reported on the
  // first sample outside the detector, after the actual crossing.
  const auto exit = sdk::readField<double>(*guide, "exitTime");
  const auto entry = sdk::readField<double>(*guide, "enterTime");
  if (!exit || !entry ||
      !(std::abs(*exit - 4 * 21541.0 / 6) < 1e-6 &&
        std::abs(*entry - 5 * 21541.0 / 6) < 1e-6))
    throw std::runtime_error("wrong guide sensor transition time");
  std::cout << "Guide lost for " << *entry - *exit << " s between samples\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Telescope tracking: " << error.what() << '\n';
  return 1;
}
