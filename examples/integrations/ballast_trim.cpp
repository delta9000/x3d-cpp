// Calibrate the aft pressure gauge in a submersible's rectangular trim tank.
// Gauge readings are metres of water above the aft bottom corner. Assume
// pitch about Z only and a horizontal free surface after the water settles.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
// Integrate depth along the counterclockwise outline. Dry edges contribute
// nothing. A partly wet edge contributes a triangle up to the waterline.
double wetArea(const std::array<SFVec3f, 4> &corners, double level) {
  double area = 0;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const auto a = corners[i], b = corners[(i + 1) % corners.size()];
    const double da = level - a.y, db = level - b.y;
    if (da <= 0 && db <= 0)
      continue;
    const double dx = b.x - a.x;
    if (da >= 0 && db >= 0)
      area += dx * (da + db) / 2;
    else {
      const double wet = da > 0 ? da : db;
      area += dx * wet * wet / (2 * std::abs(db - da));
    }
  }
  return area;
}
} // namespace

int main() try {
  constexpr auto vessel = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform DEF="Hull"><Shape><Box size="2 1 0.5"/></Shape></Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(vessel, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing trim tank");
  const auto id = frame.added.front();
  const auto &feed = session->extractor();
  const auto tank = feed.localBounds(id);
  const auto read = [&](double head) {
    const auto &pose = feed.item(id).worldTransform;
    const auto corner = [&](float x, float y) {
      return pose.transformPoint({x, y, 0});
    };
    const auto lo = tank.min, hi = tank.max;
    const std::array section{corner(lo.x, lo.y), corner(hi.x, lo.y),
                             corner(hi.x, hi.y), corner(lo.x, hi.y)};
    return 1000 * tank.size().z * wetArea(section, section.front().y + head);
  };

  const auto level = read(.5);
  auto *hull = session->scene().defs.at("Hull").get();
  const x3d::core::SFRotation bowUp{0, 0, 1, std::atan(.5f)};
  if (session->context().writeField(hull, "rotation", bowUp) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not pitch the hull");
  session->tick(1);
  session->delta();
  const auto box = feed.sceneWorldBounds().size();
  const double envelope = 1000 * box.x * box.y * box.z;
  // With a 1 in 2 slope the half-full surface crosses opposite corners.
  // Half that gauge head fills a triangle with 1 m base and 0.5 m height.
  const double halfHead = 2 / std::sqrt(5.);
  const double remaining = read(halfHead / 2);
  const double target = read(halfHead);
  std::cout << "Pitched bounding box " << envelope << " L, tank capacity "
            << read(2 * halfHead) << " L\n"
            << "Aft head " << halfHead / 2 << " m, " << remaining
            << " L left. Pump in " << target - remaining << " L to reach "
            << halfHead << " m at half fill.\n";
  if (!(std::abs(envelope - 2000) < .01 && std::abs(level - 500) < .01 &&
        std::abs(target - level) < .01 && std::abs(remaining - 125) < .01 &&
        std::abs(read(0)) < .01 && std::abs(read(2 * halfHead) - 1000) < .01))
    throw std::runtime_error("tank calibration disagrees with wedge volumes");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Ballast trim failed: " << error.what() << '\n';
  return 1;
}
