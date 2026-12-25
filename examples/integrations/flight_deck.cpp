// Calibrate two adjoining cockpit displays on final approach. Check that
// the runway lights cross the seam continuously as the pilot leans sideways.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
// Threshold lights 100 m ahead and 5 m below the pilot. The last two
// markers are past the draw distance and behind the aircraft, respectively.
constexpr auto approach = R"(<X3D profile="Interchange" version="4.0">
  <Scene>
    <Transform translation="-15 -5 -100">
      <Shape DEF="Lamp">
        <Appearance><Material emissiveColor="0 1 0"/></Appearance>
        <Box size="0.3 0.15 0.3"/>
      </Shape>
    </Transform>
    <Transform translation="0 -5 -100"><Shape USE="Lamp"/></Transform>
    <Transform translation="15 -5 -100"><Shape USE="Lamp"/></Transform>
    <Transform translation="0 -5 -1500"><Shape USE="Lamp"/></Transform>
    <Transform translation="0 -5 30"><Shape USE="Lamp"/></Transform>
  </Scene>
</X3D>)";

// Each 1920 x 1080 screen is one metre wide, one metre in front of the seat.
sdk::ViewVolume panel(SFVec3f eye, float left) {
  constexpr float halfHeight = 9.f / 32;
  const SFVec3f ll{left, -halfHeight, -1}, lr{left + 1, -halfHeight, -1},
      ul{left, halfHeight, -1};
  const auto projection =
      sdk::offAxisProjection(eye, ll, lr, ul, 0.1, 1000, true);
  return {projection * sdk::offAxisView(eye, ll, lr, ul),
          sdk::ClipDepth::ZeroToOne,
          sdk::ViewEye{eye, {0, 1, 0}},
          {1920, 1080}};
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(approach, sdk::Encoding::XML));
  auto &feed = session->extractor();
  double now = 0;
  for (float offset : {-0.1f, 0.f, 0.1f}) {
    const SFVec3f eye{offset, 0, 0};
    const std::array views{panel(eye, -1), panel(eye, 0)};
    if (!session->setViews(views))
      throw std::runtime_error("cockpit display registration failed");
    session->tick(now);
    now += 0.5;

    // The threshold projects 0.05 m (96 pixels) below screen centre.
    // Follow each panel's seam ray out to the same world-space plane.
    const auto threshold = [&](std::size_t index, float x) {
      session->fullSnapshot(index);
      const auto ray =
          sdk::cameraRay(feed.camera(), {0, 0, 1920, 1080}, x, 444);
      if (!(ray.direction.z < 0))
        throw std::runtime_error("seam ray points away from the runway");
      return ray.pointAt((-100 - ray.origin.z) / ray.direction.z);
    };
    const auto left = threshold(0, 1920);
    const auto right = threshold(1, 0);
    // The ray goes from x=offset at z=0 through x=0 at z=-1.
    for (auto point : {left, right})
      if (!(std::hypot(point.x + 99 * offset, point.y + 5) < 0.001f))
        throw std::runtime_error(
            "seam misses the calibration point by over 1 mm");

    // Cull all placements for both panels together. Bit 0 selects the left
    // panel and bit 1 the right. A lamp straddling the seam needs both.
    std::vector<std::uint16_t> masks(feed.itemCount());
    feed.visiblePlacements(views, masks);
    const auto &lights = feed.placementOrder();
    const unsigned centre = offset < 0 ? 1 : offset > 0 ? 2 : 3;
    if (lights.size() != 5 || masks.at(lights[0]) != 1 ||
        masks.at(lights[1]) != centre || masks.at(lights[2]) != 2 ||
        masks.at(lights[3]) || masks.at(lights[4]))
      throw std::runtime_error("incorrect runway light visibility");
    std::cout << "Eye offset " << offset << " m, seam at threshold x=" << left.x
              << " m, centre lamp on "
              << std::array{"neither", "left", "right",
                            "both"}[masks.at(lights[1])]
              << '\n';
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Flight deck: " << error.what() << '\n';
  return 1;
}
