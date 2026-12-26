// Estimate steady cornering speed from a bicycle camera on a 23 m bend.
// Compare the rider's lean from vertical with lean from the track normal.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // A quarter turn into the bend, the camera faces west. The boards
  // slope up to the rider's right. Both rider and track inherit the bank.
  constexpr auto bend = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Transform rotation="0 1 0 1.570796327">
      <Transform translation="23 0 0" rotation="0 0 1 .610865238">
        <Shape><Box size="7 .02 2"/></Shape>
        <Transform DEF="Bike">
          <Viewpoint position="0 1.4 0"/>
        </Transform>
      </Transform>
    </Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(bend, sdk::Encoding::XML));
  const auto bike = session->scene().defs.at("Bike");
  constexpr double rad = std::numbers::pi / 180;
  std::cout << std::fixed << std::setprecision(3);

  struct Trial {
    int relative;
    double speedKmh;
  };
  double time = 0;
  for (const auto trial :
       {Trial{-7, 39.431}, Trial{0, 45.250}, Trial{7, 51.312}}) {
    if (session->context().postEvent(
            bike.get(), "set_rotation",
            x3d::core::SFRotation{0, 0, 1, float(trial.relative * rad)}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("bike roll rejected");
    session->tick(time++);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing track");
    const auto &feed = session->extractor();
    const auto track = feed.item(frame.added.front()).worldTransform;
    const auto camera = feed.camera();
    const auto ray = sdk::cameraRay(camera, {0, 0, 800, 600}, 400, 300);

    // Roll leaves the central sightline unchanged. Express both reference
    // directions in camera space to measure signed angles in the image.
    const auto tilt = [&](x3d::core::SFVec3f up) {
      const auto p = camera.viewMatrix.transformDirection(up);
      return std::atan2(double(p.x), double(p.y));
    };
    const double lean = tilt({0, 1, 0});
    const double relative = tilt(track.transformDirection({0, 1, 0}));
    const auto contact = track.transformPoint({});
    const double radius = std::hypot(contact.x, contact.z);
    // In a steady turn the lateral acceleration is g times tan(lean).
    const double kmh = 3.6 * std::sqrt(9.81 * radius * std::tan(lean));
    std::cout << "Sightline (" << ray.direction.x << ", " << ray.direction.y
              << ", " << ray.direction.z << "), lean " << relative / rad
              << " deg from track normal, " << lean / rad
              << " deg from vertical, " << kmh << " km/h\n";
    if (!(std::hypot(ray.direction.x + 1, ray.direction.y, ray.direction.z) <
              1e-5 &&
          std::abs(relative / rad - trial.relative) < .001 &&
          std::abs(lean / rad - (35 + trial.relative)) < .001 &&
          std::abs(kmh - trial.speedKmh) < .001))
      throw std::runtime_error("unexpected camera roll or cornering speed");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Velodrome failed: " << error.what() << '\n';
  return 1;
}
