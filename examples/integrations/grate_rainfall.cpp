// Estimate direct rain through a recessed grate. Ignore runoff and splash.
// Each sample spans one strip across the width of the opening.
#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Collision DEF="Grate" bboxDisplay="true" visible="false" bboxCenter=".4 0 0" bboxSize=".8 .02 .4">
    <MetadataFloat containerField="metadata" name="rain" reference="urn:gutter:mm-per-hour" value="75"/>
    <Transform translation=".05 0 0"><Shape DEF="Bar"><Box size=".1 .02 .4"/></Shape></Transform>
    <Transform translation=".35 0 0"><Shape USE="Bar"/></Transform>
    <Transform translation=".55 0 0"><Shape USE="Bar"/></Transform>
  </Collision></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto grate = s->scene().defs.at("Grate");
  const auto &cover = dynamic_cast<const xn::Collision &>(*grate);
  const auto rain =
      dynamic_cast<const xn::MetadataFloat &>(*cover.getMetadata())
          .getValue()
          .at(0);
  if (!s->fullSnapshot().added.empty())
    return 1;
  const auto guide = s->extractor().boundingBoxDisplays().at(0);
  const auto opening = sdk::Aabb::fromCenterSize(guide.center, guide.size)
                           .transformed(guide.world);
  const auto strip = opening.size().x / 8;
  auto inflow = [&]() {
    int free = 0;
    for (int i = 0; i < 8; i++) {
      const float x = opening.min.x + (i + .5f) * strip;
      const auto ray = sdk::Ray{{x, 1, 0}, {0, -1, 0}};
      const auto bar = s->context().collide(ray, 2);
      if (bar.budgetExceeded)
        return -1.f;
      if (!bar.hit)
        ++free;
    }
    // One millimetre of rain on a square metre deposits one litre.
    return strip * free * opening.size().z * rain;
  };
  const auto covered = inflow();
  if (s->context().writeField(grate.get(), "enabled", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  const auto open = inflow();
  std::cout << "Through grate " << covered << " L/h, uncovered " << open
            << " L/h\n";
  return !(guide.authored && std::abs(covered - 15) < 1e-5 &&
           std::abs(open - 24) < 1e-5);
}
