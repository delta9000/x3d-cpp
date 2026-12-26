// At a banquet, keep an aisle free for a drop leaf even while the
// preview hides it. Count new seats only on the actual deployed edge.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto venue = R"(<X3D profile="Full" version="4.1"><Scene>
 <Transform translation="3 0 0">
  <Inline DEF="Leaf" url='"table.x3d"' visible="false" bboxDisplay="true"
   bboxCenter=".5 .75 0" bboxSize="1 .1 2.5" description="Drop leaf">
    <MetadataInteger containerField="metadata" name="pitch_mm" reference="urn:banquet:seat" value="600"/>
  </Inline>
 </Transform>
 </Scene></X3D>)";
  int requests = 0;
  sdk::InlineResolver leaf = [&](const auto &urls,
                                 const auto &) -> std::shared_ptr<sdk::Scene> {
    if (urls.at(0) != "table.x3d")
      return {};
    ++requests;
    return std::make_shared<sdk::Scene>(sdk::parseDocument(R"(
   <X3D profile="Full" version="4.1"><Scene>
   <Transform translation=".375 .75 0"><Shape><Box size=".75 .04 2.25"/></Shape></Transform>
   </Scene></X3D>)",
                                                           sdk::Encoding::XML)
                                            .scene);
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(venue, sdk::Encoding::XML, "", {}, leaf));
  s->tick(0);
  if (!s->fullSnapshot().added.empty() || requests != 1)
    return 1;
  auto &feed = s->extractor();
  auto envelope = feed.boundingBoxDisplays().at(0);
  const auto end =
      envelope.world.transformPoint(envelope.center).x + envelope.size.x / 2;
  const auto aisle = 5.25 - end;
  auto panel = s->scene().defs.at("Leaf");
  if (!envelope.authored ||
      s->context().writeField(panel.get(), "visible", true) !=
          sdk::FieldWriteResult::Ok)
    return 2;
  s->tick(1);
  if (s->fullSnapshot().added.size() != 1)
    return 3;
  auto meta = sdk::readField<x3d::core::SFNode>(*panel, "metadata").value();
  const auto pitch =
      sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  auto seats = std::floor(feed.sceneWorldBounds().size().z * 1000 / pitch);
  std::cout << aisle << " m aisle, " << seats << " extra seats\n";
  return !(aisle == 1.25 && seats == 3 && requests == 1);
}
