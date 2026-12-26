// Pendant lights hang at different depths. Reserve space for draggable
// handles before the lighting designer opens the edit overlay.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  auto shop =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <Viewpoint fieldOfView="1.570796327" position="0 0 10"/>
 <ScreenGroup DEF="Handle" visible="false" bboxDisplay="true" bboxCenter="4 0 0" bboxSize="20 20 0">
   <MetadataInteger name="min_gap_px" reference="urn:pendant:drag" value="6" containerField="metadata"/>
   <Transform translation="4 0 0"><Shape><Disk2D outerRadius="10"/></Shape></Transform>
 </ScreenGroup>
 <Transform translation="1 0 -10"><ScreenGroup USE="Handle"/></Transform>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &ctx = shop->context();
  auto &feed = shop->extractor();
  const auto handle = shop->scene().defs.at("Handle");
  const auto label = sdk::readField<SFNode>(*handle, "metadata").value();
  const int margin = sdk::readField<MFInt32>(*label, "value").value().at(0);
  for (int side : {600, 1200}) {
    ctx.setSurface({side, side});
    shop->tick(side / 600);
    const auto boxes = feed.boundingBoxDisplays();
    if (boxes.size() != 2 || !shop->fullSnapshot().added.empty())
      return 1;
    auto edge = [&](const sdk::BoundingBoxDisplayDesc &b, int sign) {
      const auto p =
          (feed.camera().viewMatrix * b.world)
              .transformPoint({b.center.x + sign * b.size.x / 2, 0, 0});
      return -side * .5f * p.x / p.z;
    };
    const auto gap = edge(boxes[1], -1) - edge(boxes[0], 1);
    std::cout << side << " px display, handle gap " << gap << " px\n";
    if (!(std::abs(gap - (side == 600 ? -5 : 10)) < .001 &&
          (gap >= margin) == (side == 1200)))
      return 2;
  }
  if (ctx.postEvent(handle.get(), "set_visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  shop->tick(3);
  return shop->fullSnapshot().added.size() != 2;
}
