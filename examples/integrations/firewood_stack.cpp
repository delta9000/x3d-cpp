// A distant firewood stack looks solid. Reconcile a yard estimate with the
// three bundles seen up close, where the fork gaps are modelled explicitly.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  auto yard =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <Viewpoint DEF="Eye" position="2 .5 8"/>
 <LOD DEF="Pile" range="8" center="2 .5 0" visible="false"
      bboxDisplay="true" bboxCenter="2 .5 0" bboxSize="4 1 1">
   <MetadataFloat name="bulk_kg_m3" reference="urn:wood:dry" value="450" containerField="metadata"/>
   <Group>
    <Transform translation=".5 .5 0"><Shape DEF="Bundle"><Box size="1 1 1"/></Shape></Transform>
    <Transform translation="2 .5 0"><Shape USE="Bundle"/></Transform>
    <Transform translation="3.5 .5 0"><Shape USE="Bundle"/></Transform>
   </Group>
   <Transform translation="2 .5 0"><Shape><Box size="4 1 1"/></Shape></Transform>
 </LOD>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &feed = yard->extractor();
  auto &ctx = yard->context();
  yard->tick(0);
  if (!yard->fullSnapshot().added.empty())
    return 1;
  const auto pile = feed.boundingBoxDisplays().at(0);
  const auto label = sdk::readField<SFNode>(*pile.node, "metadata").value();
  const auto density = sdk::readField<MFFloat>(*label, "value").value().at(0);
  if (ctx.postEvent(yard->scene().defs.at("Pile").get(), "set_visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  for (int z : {8, 7}) {
    if (ctx.postEvent(yard->scene().defs.at("Eye").get(), "set_position",
                      SFVec3f{pile.center.x, pile.center.y, float(z)}) !=
        sdk::FieldWriteResult::Ok)
      return 3;
    yard->tick(9 - z);
    float volume = 0;
    for (auto id : yard->fullSnapshot().added) {
      const auto s = feed.localBounds(id).size();
      volume += s.x * s.y * s.z;
    }
    const auto level = sdk::readField<int>(*pile.node, "level_changed").value();
    const float fill = volume / (pile.size.x * pile.size.y * pile.size.z);
    std::cout << z << " m, level " << level << ", apparent " << volume * density
              << " kg at " << fill * 100 << "% fill\n";
    if (level != z - 7 || volume * density != (z == 8 ? 1800 : 1350) ||
        fill != (z == 8 ? 1.f : .75f))
      return 4;
  }
}
