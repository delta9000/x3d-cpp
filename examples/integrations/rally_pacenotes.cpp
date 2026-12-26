// A rally simulator switches from the scenery to pace notes in thick dust.
// Route S is fraction of distance along the road, not horizontal progress.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto stage = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><ElevationGrid xDimension="3" zDimension="2" xSpacing="12" zSpacing="6"
    height="0 5 5 0 5 5">
   <MetadataFloat DEF="Trip" containerField="metadata" name="stageMetres" reference="urn:rally:pace" value="25"/>
   <TextureCoordinate containerField="texCoord" point="0 0 .52 0 1 0  0 1 .52 1 1 1"/>
   <FogCoordinate containerField="fogCoord" depth="0 .5 1  0 .5 1"/>
 </ElevationGrid></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto distance = sdk::readField<x3d::core::MFFloat>(
                            *stage->scene().defs.at("Trip"), "value")
                            .value()
                            .at(0);
  const auto id = stage->fullSnapshot().added.at(0);
  const auto &road = *stage->extractor().item(id).mesh;
  int blind = 0;
  double call = -1;
  for (float east : {6.f, 12.f, 18.f, 24.f}) {
    const auto pick = stage->context().pick({{east, 10, 3}, {0, -1, 0}});
    if (!pick.hit || pick.triangleIndex >= 4)
      return 1;
    auto fog = [&](int j) {
      return road.fogDepths.at(road.indices.at(3 * pick.triangleIndex + j));
    };
    auto b = pick.barycentric;
    double dust = b.x * fog(0) + b.y * fog(1) + b.z * fog(2);
    double chainage = pick.texCoord.x * distance;
    double expected = east <= 12 ? east * 13 / 12. : east + 1;
    if (!(std::abs(chainage - expected) < 1e-5 &&
          std::abs(dust - east / 24) < 1e-5))
      return 2;
    if (dust >= .5 && ++blind == 1)
      call = chainage;
  }
  auto shoulder = stage->context().pick({{6, 10, 6.1f}, {0, -1, 0}});
  std::cout << "First pace note at " << call << " m, " << blind
            << " dusty checkpoints\n";
  return !(std::abs(call - 13) < 1e-5 && blind == 3 && !shoulder.hit);
}
