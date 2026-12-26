// Lay out a chalk labyrinth from an artist's north-facing plan. The venue
// doubles the depth of the drawing, turns it, then shifts the entrance.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto festival = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <GeoTransform geoSystem='"GC"' geoCenter="6378137 0 0" visible="false"
      bboxCenter="1 0 0" bboxSize="2 .1 4" bboxDisplay="true"
      scale="2 1 1" scaleOrientation="0 1 0 1.57079633"
      rotation="0 1 0 1.57079633" translation="5 0 -3">
     <GeoOrigin containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
     <MetadataFloat DEF="Stride" containerField="metadata" name="rowPitch"
       reference="urn:art:metres" value=".5"/>
     <Shape><IndexedLineSet coordIndex="0 1 2 3 4 -1">
      <Coordinate point="0 0 -2  2 0 -2  2 0 2  0 0 2  0 0 -1"/>
     </IndexedLineSet></Shape>
   </GeoTransform>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  if (!festival->fullSnapshot().added.empty())
    return 1;
  const auto pitch = sdk::readField<x3d::core::MFFloat>(
                         *festival->scene().defs.at("Stride"), "value")
                         .value()
                         .at(0);
  const auto plan = festival->extractor().boundingBoxDisplays().at(0);
  auto origin = plan.center;
  origin.z -= plan.size.z / 2;
  origin.x -= plan.size.x / 2;
  const auto gate = plan.world.transformPoint(origin);
  auto far = origin;
  far.z += plan.size.z;
  const auto turn = plan.world.transformPoint(far);
  const auto rows = std::lround((turn.x - gate.x) / pitch);
  auto inverse = plan.world.tryInverse();
  if (!plan.authored || !inverse)
    return 1;
  // A chalk mark one row past the east edge must fall outside the plan.
  const auto extra = inverse->transformPoint({turn.x + pitch, turn.y, turn.z});
  std::cout << "Gate " << gate.x << " m east, " << -gate.z << " m north, "
            << rows << " row intervals\n";
  return !(std::abs(gate.x - 1) < 1e-5 && std::abs(gate.z + 3) < 1e-5 &&
           rows == 16 && extra.z > plan.center.z + plan.size.z / 2 &&
           std::abs(extra.z - 2.25) < 1e-5);
}
