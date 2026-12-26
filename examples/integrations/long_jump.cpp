// A judge marks the heel on a one-tenth scale pit. Measure perpendicular
// to the board in the survey frame even when the mark is off centre.
#include "x3d/nodes/GeoTouchSensor.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions opts;
  opts.interaction.pointingSensors = true;
  auto pit = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Transform scale=".1 .1 .1">
   <GeoTouchSensor DEF="Mark" geoSystem='"GC"' description="Red lane" enabled="false">
     <MetadataDouble DEF="Board" containerField="metadata" name="takeoffY"
       reference="urn:athletics:ecef-metres" value="1"/>
     <GeoOrigin containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
   </GeoTouchSensor>
   <Transform translation="6 -.25 0"><Shape><Box size="10 .5 3"/></Shape></Transform>
  </Transform>
 </Scene></X3D>)",
                         sdk::Encoding::XML),
      opts);
  auto &ctx = pit->context();
  const auto &defs = pit->scene().defs;
  auto &mark = dynamic_cast<x3d::nodes::GeoTouchSensor &>(*defs.at("Mark"));
  const auto board =
      sdk::readField<x3d::core::MFDouble>(*defs.at("Board"), "value")
          .value()
          .at(0);
  pit->tick(0);
  ctx.setPointerPresent(true);
  ctx.setPointer({{.8756f, 1, -.1f}, {0, -1, 0}});
  pit->tick(1);
  if (mark.getIsOver() || mark.getIsActive())
    return 1;
  if (ctx.writeField(&mark, "enabled", true) != sdk::FieldWriteResult::Ok)
    return 2;
  ctx.setPointerButton(true);
  pit->tick(2);
  if (!mark.getIsActive())
    return 3;
  ctx.setPointerButton(false);
  pit->tick(3);
  auto heel = mark.getHitGeoCoord_changed();
  auto cm = std::floor(100 * (heel.y - board));
  std::cout << mark.getDescription() << " jump " << cm << " cm, lateral offset "
            << heel.z << " m\n";
  return !(mark.getDescription() == "Red lane" && mark.getTouchTime() == 3 &&
           cm == 775 && std::abs(heel.z - 1) < 1e-5);
}
