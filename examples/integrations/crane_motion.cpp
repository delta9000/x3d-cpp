// Compare two gantry crane paths. Both lift a container 9 m then carry it
// 27 m along the quay. Only one profile comes to a stop at the corner.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto quay = R"(<X3D profile="Immersive" version="4.0">
  <head><component name="Interpolation" level="4"/></head>
  <Scene>
    <Transform DEF="Free" translation="0 0 -3">
      <Shape DEF="Cargo"><Box size="6 2.6 2.4"/></Shape>
    </Transform>
    <Transform DEF="Stop" translation="0 0 3"><Shape USE="Cargo"/></Transform>
    <TimeSensor DEF="Lift" cycleInterval="24"/>
    <SplinePositionInterpolator DEF="Smooth" key="0 0.5 1"
       keyValue="0 0 -3  0 9 -3  27 9 -3"/>
    <SplinePositionInterpolator DEF="Staged" key="0 0.5 1"
       keyValue="0 0 3  0 9 3  27 9 3" keyVelocity="0 0 0  0 0 0  0 0 0"/>
    <ROUTE fromNode="Lift" fromField="fraction_changed" toNode="Smooth" toField="set_fraction"/>
    <ROUTE fromNode="Lift" fromField="fraction_changed" toNode="Staged" toField="set_fraction"/>
    <ROUTE fromNode="Smooth" fromField="value_changed" toNode="Free" toField="set_translation"/>
    <ROUTE fromNode="Staged" fromField="value_changed" toNode="Stop" toField="set_translation"/>
  </Scene>
</X3D>)";

struct Envelope {
  const char *name;
  double west = 0, top = 0;
  int incursions = 0;
};
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(quay, sdk::Encoding::XML));
  auto &feed = session->extractor();
  const auto initial = session->fullSnapshot();
  if (initial.added.size() != 2)
    throw std::runtime_error("missing crane load");
  std::array lanes{Envelope{"Continuous"}, Envelope{"Stop at corner"}};
  for (int frame = 0; frame <= 24 * 10; ++frame) {
    session->tick(frame / 10.0);
    session->delta();
    for (const auto id : initial.added) {
      const auto box =
          feed.localBounds(id).transformed(feed.item(id).worldTransform);
      if (box.empty || !std::isfinite(box.min.x) || !std::isfinite(box.max.y))
        throw std::runtime_error("invalid cargo bounds");
      auto &lane = lanes[box.center().z < 0 ? 0 : 1];
      lane.west = std::min(lane.west, double(box.min.x));
      lane.top = std::max(lane.top, double(box.max.y));
      // Half a metre of room before the west wall, 25 cm below the beam.
      if (box.min.x < -3.5f || box.max.y > 10.55f)
        ++lane.incursions;
      if (frame == 240 && std::abs(box.center().x - 27) > 1e-4f)
        throw std::runtime_error("load failed to reach the handoff");
    }
  }
  for (const auto &lane : lanes)
    std::cout << lane.name << "  west edge " << lane.west << " m, top "
              << lane.top << " m, " << lane.incursions
              << " samples outside clearance\n";
  // The central tangent is (13.5,4.5). Hermite's off-axis terms peak at
  // 4/27 of the tangent, 8 and 16 seconds into the move respectively.
  if (!lanes[0].incursions || lanes[1].incursions ||
      std::abs(lanes[0].west + 5) > 1e-4 ||
      std::abs(lanes[0].top - (10.3 + 2.0 / 3)) > 1e-4 ||
      std::abs(lanes[1].west + 3) > 1e-4 ||
      std::abs(lanes[1].top - 10.3) > 1e-4)
    throw std::runtime_error("unexpected swept envelope");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Crane motion failed: " << e.what() << '\n';
  return 1;
}
