// Replay forklift telemetry as the viewer pose. Compare a loading-zone
// occupancy log from sparse samples and from the interpolated trajectory.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto aisle = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Transform translation="10 1.5 0">
    <ProximitySensor DEF="Bay" size="4 3 3"/>
    <PointLight DEF="Lamp" on="false" radius="2"/>
  </Transform>
  <ROUTE fromNode="Bay" fromField="isActive" toNode="Lamp" toField="set_on"/>
</Scene></X3D>)";

struct Passage {
  double enter, exit;
};

Passage replay(int interval) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(aisle, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto sensor = session->scene().defs.at("Bay");
  const auto lamp = session->scene().defs.at("Lamp");

  // Travel along the centre of the aisle at 2 m/s. The zone occupies
  // x = [8,12]. Its local X runs from -2 to +2, including the boundary.
  for (int t = 0; t <= 4; t += interval) {
    const float x = 6 + 2 * t;
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation({x, 1.5f, 0})))
      throw std::runtime_error("truck pose rejected");
    session->tick(t);
    const bool active = sdk::readField<bool>(*sensor, "isActive").value();
    const bool lit = sdk::readField<bool>(*lamp, "on").value();
    if (active != (x >= 8 && x <= 12) || lit != active)
      throw std::runtime_error("lamp disagrees with occupancy");
    if (active) {
      const auto local =
          sdk::readField<x3d::core::SFVec3f>(*sensor, "position_changed")
              .value();
      if (!(std::abs(local.x - (x - 10)) < 1e-5))
        throw std::runtime_error("unexpected local vehicle position");
    }
  }

  Passage trip{sdk::readField<double>(*sensor, "enterTime").value(),
               sdk::readField<double>(*sensor, "exitTime").value()};
  std::cout << "Interval " << interval << " s, entry " << trip.enter
            << " s, exit " << trip.exit << " s, dwell "
            << trip.exit - trip.enter << " s\n";
  return trip;
}
} // namespace

int main() try {
  // Outside-to-outside telemetry can skip the whole zone. Keep the coarse
  // reading for diagnosis and subdivide linearly before driving the sensor.
  replay(4);
  for (int step : {2, 1}) {
    const auto times = replay(step);
    if (!(std::abs(times.enter - 1) < 1e-6 && std::abs(times.exit - 3) < 1e-6))
      throw std::runtime_error("wrong boundary crossing time");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Forklift replay failed: " << e.what() << '\n';
  return 1;
}
