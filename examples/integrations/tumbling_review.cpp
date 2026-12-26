// Reveal measured contact patches on a tumbling replay. A footprint
// touching the square's boundary counts as inside. Only positive overrun
// counts.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto replay = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape><Rectangle2D size="12 12"/></Shape>
  <Transform translation="5.875 0 .01"><Shape DEF="Toe" visible="false">
   <Rectangle2D DEF="Print" size=".25 .125">
     <MetadataInteger DEF="Ruler" containerField="metadata" name="mmPerUnit" reference="urn:tumbling:mat" value="1000"/>
   </Rectangle2D>
  </Shape></Transform>
  <Transform translation="5.95 1 .01" rotation="0 0 1 1.57079633"><Shape DEF="Heel" visible="false">
    <Rectangle2D USE="Print"/>
  </Shape></Transform></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto mm = sdk::readField<x3d::core::MFInt32>(
                *replay->scene().defs.at("Ruler"), "value")
                .value()
                .at(0);
  auto initial = replay->fullSnapshot();
  auto &feed = replay->extractor();
  if (initial.added.size() != 1)
    return 1;
  auto edge = feed.localBounds(initial.added.at(0)).max.x;
  for (auto name : {"Toe", "Heel"})
    if (replay->context().writeField(replay->scene().defs.at(name).get(),
                                     "visible",
                                     true) != sdk::FieldWriteResult::Ok)
      return 2;
  replay->tick(1);
  auto frame = replay->fullSnapshot();
  if (frame.added.size() != 3)
    return 3;
  int onLine = 0, outside = 0;
  float excess = 0;
  for (auto id : frame.added) {
    const auto &item = feed.item(id);
    if (item.path.back()->getDEF().empty())
      continue;
    float far = 0;
    for (const auto &p : item.mesh->positions) {
      auto q = item.worldTransform.transformPoint(p);
      far = std::max({far, std::abs(q.x), std::abs(q.y)});
    }
    onLine += far == edge;
    outside += far > edge;
    excess = std::max(excess, (far - edge) * mm);
  }
  std::cout << onLine << " on line, " << outside << " outside by " << excess
            << " mm\n";
  return !(onLine == 1 && outside == 1 && std::abs(excess - 12.5) < .001);
}
