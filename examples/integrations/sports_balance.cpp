// Check a tandem racing canoe's trim after sliding the bow seat. The crew
// share one mass specification, but each physical placement must count.
#include "x3d/sdk.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto crew = R"(<X3D profile="Full" version="4.0"><Scene>
  <HAnimSegment DEF="Hull" mass="20" momentsOfInertia="1 0 0  0 80 0  0 0 80">
    <Shape><Box size="6.9 0.2 0.45"/></Shape>
  </HAnimSegment>
  <Transform translation="-1 0 0">
    <HAnimSegment DEF="Athlete" mass="75" momentsOfInertia="5 0 0  0 3 0  0 0 5">
      <Shape><Box size="0.45 0.9 0.4"/></Shape>
    </HAnimSegment>
  </Transform>
  <Transform DEF="Bow" translation="1 0 0"><HAnimSegment USE="Athlete"/></Transform>
</Scene></X3D>)";
}

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(crew, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  auto seat = defs.at("Bow");
  double time = 0;
  for (float x : {1.f, 1.2f, 1.f}) {
    if (ctx.postEvent(seat.get(), "set_translation",
                      x3d::core::SFVec3f{x, 0, 0}) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("seat adjustment rejected");
    session->tick(time++);
    std::vector<sdk::SegmentPlacement> placements;
    // One untransformed Shape per segment. worldTransformAny(Athlete)
    // would return just one frame for both crew members.
    for (auto id : session->fullSnapshot().added) {
      const auto &item = session->extractor().item(id);
      const auto *segment = item.path.at(item.path.size() - 2);
      placements.push_back({segment, item.worldTransform});
    }
    const auto load = sdk::massProperties(placements);
    std::cout << "Bow " << x << " m, trim offset " << load.centerOfMass.x * 1000
              << " mm, yaw inertia " << load.inertia[4] << " kg m^2\n";
    // Shift the second moment about the hull origin back to the crewed centre.
    const double center = 75 * (x - 1.) / 170;
    const double yaw = 80 + 2 * 3 + 75 * (1 + x * x) - 170 * center * center;
    if (load.segments != 3 || load.mass != 170 ||
        !(std::abs(load.centerOfMass.x - center) < 1e-6 &&
          std::abs(load.inertia[4] - yaw) < 1e-4))
      throw std::runtime_error("placement weights or yaw moment disagree");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Canoe balance failed: " << e.what() << '\n';
  return 1;
}
