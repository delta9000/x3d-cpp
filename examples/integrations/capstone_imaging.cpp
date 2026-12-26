// Can an overhead archive photo resolve the lettering on a stone cap?
// Compare the fixed survey camera with the same camera after viewAll.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  const auto monument = R"(<X3D profile="Full" version="4.1"><Scene>
   <GeoViewpoint DEF="Eye" viewAll="true" position="0 0 100" fieldOfView="1.04719755"
        orientation="1 0 0 -1.57079633">
     <MetadataInteger DEF="Scan" containerField="metadata" name="pixelsPerSide"
       reference="urn:stone:plate" value="1000"/>
     <GeoOrigin containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
   </GeoViewpoint>
   <Transform translation="6 2 0"><Shape><Box size="2 4 4"/></Shape></Transform>
 </Scene></X3D>)";
  for (bool fit : {false, true}) {
    sdk::SessionOptions opts;
    opts.interaction.navigation = fit;
    auto plate = sdk::RuntimeSession::create(
        sdk::parseDocument(monument, sdk::Encoding::XML), opts);
    const auto &defs = plate->scene().defs;
    const auto pixels =
        sdk::readField<x3d::core::MFInt32>(*defs.at("Scan"), "value")
            .value()
            .at(0);
    plate->context().setSurface({pixels, pixels});
    plate->tick(0);
    const auto camera = plate->extractor().camera();
    const auto cap = camera.viewMatrix.transformPoint({6, 4, 0});
    const double pitch =
        -2000 * cap.z * std::tan(camera.fieldOfView / 2) / pixels;
    const auto pivot =
        sdk::readField<x3d::core::SFVec3d>(*defs.at("Eye"), "centerOfRotation")
            .value();
    // A 3 m bounding sphere fits at 6 m from centre, 4 m above the cap.
    std::cout << "Navigation " << fit << ", " << pitch << " mm/px, pivot at "
              << pivot.z << " m elevation\n";
    if (!(std::abs(pitch - (fit ? 4.618802 : 110.85125)) < .001 &&
          (pitch <= 5) == fit))
      return 1;
    if (fit && !(std::abs(pivot.z - 2) < .001 &&
                 std::abs(pivot.y - .000053899) < 1e-8))
      return 2;
  }
}
