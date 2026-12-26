// Turn clicks on two orchard blocks into work orders. Crews identify
// each tree by block, row from the west and bay from the south.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // The equatorial orchard is level with the survey stake. Leave a 4 m
  // access lane between the blocks. The crew's receiver expects lon, lat.
  constexpr auto orchard = R"(<X3D profile="Full" version="4.0"><Scene>
    <Group>
      <GeoTouchSensor DEF="Tree" geoSystem='"GD" "WE" "longitude_first"'>
        <GeoOrigin containerField="geoOrigin" geoCoords="0 -78 2400" rotateYUp="true"/>
      </GeoTouchSensor>
      <Transform translation="-10 -0.5 0">
        <Shape DEF="Plot"><Box size="16 1 30"/></Shape>
      </Transform>
      <Transform translation="10 -0.5 0"><Shape USE="Plot"/></Transform>
    </Group>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(orchard, sdk::Encoding::XML), options);
  auto &ctx = session->context();
  const auto &tree = *session->scene().defs.at("Tree");
  session->tick(0);
  ctx.setPointerPresent(true);

  // The last click starts on a tree and ends over the lane. A retained
  // geographic hit alone is insufficient to dispatch the crew.
  double time = 0;
  const auto point = [&](float east, float north, bool pressed) {
    ctx.setPointer({{east, 20, -north}, {0, -1, 0}});
    ctx.setPointerButton(pressed);
    session->tick(++time);
  };
  struct Click {
    float pressEast, releaseEast, north;
    char block;
    int row, bay;
  };
  constexpr Click clicks[]{
      {-12, -12, 8, 'W', 2, 5}, {16, 16, -9, 'E', 4, 2}, {5, 0, 1, '-', 0, 0}};
  std::cout << std::fixed << std::setprecision(8);
  double lastTouch = 0;
  for (const auto &click : clicks) {
    point(click.pressEast, click.north, true);
    if (!sdk::readField<bool>(tree, "isActive").value())
      throw std::runtime_error("press missed the tree");
    point(click.releaseEast, click.north, false);
    const double touch = sdk::readField<double>(tree, "touchTime").value();
    const auto geo =
        sdk::readField<x3d::core::SFVec3d>(tree, "hitGeoCoord_changed").value();
    if (!sdk::readField<bool>(tree, "isOver").value()) {
      if (click.block != '-' || touch != lastTouch)
        throw std::runtime_error("unexpected cancellation");
      std::cout << "Lane release cancelled, last longitude " << geo.x
                << " deg\n";
      continue;
    }
    if (touch != time)
      throw std::runtime_error("missing release event");
    lastTouch = touch;

    // Use the WGS84 equatorial and meridional radii at the stake to
    // convert the receiver fix back to metres for the planting grid.
    constexpr double rad = std::numbers::pi / 180;
    const double east = (geo.x + 78) * rad * (6378137 + 2400);
    const double north = geo.y * rad * (6335439.327 + 2400);
    if (!(std::hypot(east - click.releaseEast, north - click.north) < .001 &&
          std::abs(geo.z - 2400) < .001))
      throw std::runtime_error("fix disagrees with the stake");
    const char block = east < 0 ? 'W' : 'E';
    const int row = 1 + static_cast<int>((east - (east < 0 ? -18 : 2)) / 4);
    const int bay = 1 + static_cast<int>((north + 15) / 5);
    if (block != click.block || row != click.row || bay != click.bay)
      throw std::runtime_error("wrong tree selected");
    std::cout << block << " row " << row << " bay " << bay << " at " << geo.x
              << ", " << geo.y << " deg\n";
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Orchard map failed: " << e.what() << '\n';
  return 1;
}
