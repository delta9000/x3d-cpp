// Watch a survey target rise 125 mm above an equatorial benchmark.
// Compare a tangent-frame gauge with the unshifted geocentric float feed.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto gauge = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <GeoViewpoint description="Benchmark camera" position="0 0 2"
         orientation="1 0 0 -1.570796327" centerOfRotation="0 0 0"
         nearDistance=".1" farDistance="3" retainUserOffsets="false">
        <GeoOrigin DEF="Mark" containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
        <NavigationInfo containerField="navigationInfo" type='"NONE"' headlight="false"/>
      </GeoViewpoint>
      <GeoPositionInterpolator DEF="Local" key="0 1" geoSystem='"GC"'
         keyValue="6378137 0 0  6378137.125 0 0">
        <GeoOrigin USE="Mark" containerField="geoOrigin"/>
      </GeoPositionInterpolator>
      <GeoPositionInterpolator DEF="Global" key="0 1" geoSystem='"GC"'
         keyValue="6378137 0 0  6378137.125 0 0"/>
      <Transform DEF="Target"><Shape><Box size=".1 .01 .1"/></Shape></Transform>
      <ROUTE fromNode="Local" fromField="value_changed" toNode="Target" toField="set_translation"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto &nodes = gauge->scene().defs;
  for (int step = 0; step <= 4; ++step) {
    for (auto name : {"Local", "Global"}) {
      if (gauge->context().postEvent(nodes.at(name).get(), "set_fraction",
                                     step * .25f) != sdk::FieldWriteResult::Ok)
        return 1;
    }
    gauge->tick(step * 3600.);
    const auto id = gauge->fullSnapshot().added.at(0);
    auto &feed = gauge->extractor();
    const auto camera = feed.camera();
    const auto point = feed.item(id).worldTransform.transformPoint({});
    const auto range = -camera.viewMatrix.transformPoint(point).z;
    const auto mm = 1000 * (2. - range);
    const auto absolute =
        sdk::readField<x3d::core::SFVec3f>(*nodes.at("Global"), "value_changed")
            .value();
    const auto raw = 1000 * (absolute.x - 6378137.);
    std::cout << step << " h, camera uplift " << mm
              << " mm, geocentric float uplift " << raw << " mm\n";
    if (!(range > camera.nearPlane && range < camera.farPlane &&
          std::abs(mm - step * 31.25) < .001 && raw == 0))
      return 1;
  }
}
