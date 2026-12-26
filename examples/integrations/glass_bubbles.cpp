// Grade the centre of a glass blank for bubbles. A bubble just outside
// the aperture still counts if its surface crosses the cut line.
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/PickableGroup.hpp"
#include "x3d/nodes/PrimitivePickSensor.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <PickableGroup DEF="Blank" visible="false" bboxDisplay="true" objectType='"air"'
     bboxCenter=".025 0 0" bboxSize=".2 .15 .01">
    <MetadataFloat containerField="metadata" name="diameterLimit" reference="urn:glass:mm" value="3"/>
    <Shape><Sphere radius=".001"/></Shape>
    <Transform translation=".051 0 0"><Shape><Sphere DEF="Edge" radius=".002"/></Shape></Transform>
    <Transform translation=".08 0 0"><Shape><Sphere radius=".004"/></Shape></Transform>
  </PickableGroup>
  <PrimitivePickSensor DEF="Aperture" objectType='"air"' sortOrder="ALL" intersectionType="GEOMETRY">
   <Box containerField="pickingGeometry" size=".1 .1 .01"/>
   <PickableGroup USE="Blank" containerField="pickTarget"/>
  </PrimitivePickSensor></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &defs = s->scene().defs;
  const auto &blank =
      dynamic_cast<const xn::PickableGroup &>(*defs.at("Blank"));
  const auto &scan =
      dynamic_cast<const xn::PrimitivePickSensor &>(*defs.at("Aperture"));
  const auto limit =
      dynamic_cast<const xn::MetadataFloat &>(*blank.getMetadata())
          .getValue()
          .at(0);
  s->tick(0);
  if (!s->fullSnapshot().added.empty())
    return 1;
  const auto guide = s->extractor().boundingBoxDisplays().at(0);
  const float trim = 1000 * (guide.size.x / 2 - guide.center.x - .05f);
  float largest = 0;
  const auto hits = scan.getPickedGeometry();
  for (const auto &g : hits)
    largest = std::max(largest,
                       2000 * dynamic_cast<const xn::Sphere &>(*g).getRadius());
  std::cout << trim << " mm left trim, " << hits.size() << " bubbles, largest "
            << largest << " mm, limit " << limit << " mm\n";
  if (!scan.getIsActive() || !guide.authored || hits.size() != 2 ||
      std::ranges::find(hits, defs.at("Edge")) == hits.end() ||
      !(std::abs(trim - 25) < .001 && largest == 4 && largest > limit))
    return 1;
  if (s->context().writeField(defs.at("Blank").get(), "pickable", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  return scan.getIsActive() || !scan.getPickedGeometry().empty();
}
