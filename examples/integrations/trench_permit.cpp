// An excavation permit reserves a buffer around a proposed trench before
// the public map can show the smaller patch actually open for digging.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto dig = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <GeoLocation DEF="Permit" geoCoords="0 .001 0" visible="false"
      bboxDisplay="true" bboxCenter="2 -1 0" bboxSize="10 2 6">
     <MetadataDouble DEF="Limit" containerField="metadata" name="concessionEast"
       reference="urn:dig:metres" value="115"/>
     <GeoOrigin containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
     <Transform translation="2 -.5 0"><Shape><Box size="6 1 2"/></Shape></Transform>
   </GeoLocation>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &defs = dig->scene().defs;
  const double limit =
      sdk::readField<x3d::core::MFDouble>(*defs.at("Limit"), "value")
          .value()
          .at(0);
  auto &map = dig->extractor();
  if (!dig->fullSnapshot().added.empty())
    return 1;
  const auto permit = map.boundingBoxDisplays().at(0);
  if (!permit.authored || permit.node != defs.at("Permit").get())
    return 1;
  auto end = permit.center;
  end.x += permit.size.x / 2;
  const double overhang =
      std::max(0., permit.world.transformPoint(end).x - limit);
  if (dig->context().writeField(defs.at("Permit").get(), "visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  dig->tick(1);
  if (dig->fullSnapshot().added.size() != 1)
    return 2;
  double active = map.sceneWorldBounds().max.x - limit;
  // At the equator .001 degrees is 111.31949 m along the prime vertical.
  std::cout << "Reserved overhang " << overhang << " m, open trench " << active
            << " m past boundary\n";
  return !(std::abs(overhang - 3.31949) < .001 &&
           std::abs(active - 1.31949) < .001);
}
