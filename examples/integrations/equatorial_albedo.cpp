// Forecast the red signal on a classroom globe. Sample the southwest
// corner of each equatorial cell. Texture S carries a cloud mask.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto globe = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <DirectionalLight DEF="Day" global="true" direction="0 -1 0" color=".5 .6 .7"
        on="true" intensity=".8" ambientIntensity=".1" shadows="true" shadowIntensity=".5"/>
      <Shape><GeoElevationGrid geoGridOrigin="0 0 0" xDimension="4" zDimension="2"
           xSpacing="60" zSpacing="1" height="0 0 0 0  0 0 0 0"
           ccw="true" solid="false" creaseAngle="0" colorPerVertex="false" normalPerVertex="false">
        <GeoOrigin containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
        <Color containerField="color" color="1 .5 .3  .5 .3 .2  1 1 1"/>
        <Normal containerField="normal" vector="0 1 0  0 1 0  0 1 0"/>
        <TextureCoordinate containerField="texCoord" point="1 0  0 0  0 0  0 0  1 1  0 1  0 1  0 1"/>
      </GeoElevationGrid></Shape>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  globe->tick(0);
  const auto id = globe->fullSnapshot().added.at(0);
  auto &feed = globe->extractor();
  const auto grid = feed.item(id).mesh;
  const auto light = feed.lightFrame();
  const auto &day = light->lights.at(light->lightsOf(id).at(0));
  if (!grid || !day.shadows || grid->indices.size() != 18)
    return 1;
  // Local vertical projects onto the light axis as cos(longitude).
  // Only the first sample lies in cloud. The third is beyond sunset.
  const std::array expected{25., 12.5, 5.};
  for (std::size_t i = 0; i < 3; ++i) {
    const auto k = grid->indices.at(i * 6);
    if (grid->latticeIndex.at(k) != i)
      return 1;
    const auto n = grid->normals.at(k), d = day.worldDirection;
    const auto cosine = std::max(0.f, -(n.x * d.x + n.y * d.y + n.z * d.z));
    const auto shade = grid->texcoords.at(k).x * day.shadowIntensity;
    const auto red =
        100 * grid->colors.at(k).r * day.color.r *
        (day.ambientIntensity + day.intensity * cosine * (1 - shade));
    std::cout << 60 * i << " degrees east, " << red << "% red response\n";
    if (!(std::abs(red - expected[i]) < .001))
      return 1;
  }
  if (globe->context().writeField(globe->scene().defs.at("Day").get(), "on",
                                  false) != sdk::FieldWriteResult::Ok)
    return 1;
  globe->tick(1);
  return !globe->delta().lightsChanged ||
         !feed.lightFrame()->lightsOf(id).empty();
}
