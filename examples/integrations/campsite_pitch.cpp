// Reserve a campsite for a van and its rollout awning. The parked
// preview hides the awning. The pitch still has to clear both.
#include "x3d/sdk.hpp"

#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto camp = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="10 0 0">
      <Group DEF="Camp" bboxDisplay="true" visible="true">
        <Shape bboxDisplay="true" bboxSize="2 2 5" bboxCenter="0 0 0"><Box size="2 2 5"/></Shape>
        <Transform DEF="Canopy" translation="2.5 1 0" visible="false" bboxDisplay="true"
                   bboxCenter="0 0 0" bboxSize="3 0.25 4">
          <Shape><Box size="3 0.25 4"/></Shape>
        </Transform>
      </Group>
    </Transform>
  </Scene></X3D>)";
  auto site =
      sdk::RuntimeSession::create(sdk::parseDocument(camp, sdk::Encoding::XML));
  if (site->fullSnapshot().added.size() != 1)
    return 1;
  const auto &feed = site->extractor();
  auto boxes = feed.boundingBoxDisplays();
  if (boxes.size() != 3 || boxes[0].authored || !boxes[1].authored ||
      !boxes[2].authored)
    return 2;
  sdk::Aabb reserved;
  for (const auto &b : boxes) {
    if (b.authored)
      reserved.unionWith(
          sdk::Aabb::fromCenterSize(b.center, b.size).transformed(b.world));
  }
  const auto &group = boxes.front();
  const auto computed = sdk::Aabb::fromCenterSize(group.center, group.size)
                            .transformed(group.world);
  const auto parked = feed.sceneWorldBounds();
  if (parked.size().x != 2 || reserved.min.x != 9 || reserved.max.x != 14 ||
      computed.min != reserved.min || computed.max != reserved.max)
    return 3;
  auto *awning = site->scene().defs.at("Canopy").get();
  if (site->context().writeField(awning, "visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 4;
  site->tick(1);
  const auto show = site->delta();
  const auto open = feed.sceneWorldBounds();
  std::cout << "Van " << parked.size().x << " m, pitch " << computed.size().x
            << " m, deployed footprint " << open.size().x * open.size().z
            << " m^2 bounding rectangle\n";
  return show.replacement != sdk::ReplacementReason::NodeEdit ||
         show.added.size() != 2 || open.min != reserved.min ||
         open.max != reserved.max;
}
