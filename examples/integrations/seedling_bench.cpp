// Assign nursery pots to an L-shaped bench. Its two horizontal outlines
// supply a convex broad phase. Check the missing corner before watering.
#include "x3d/sdk.hpp"
#include <iostream>
#include <set>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <LayerSet order="1"><Layer objectType='"pots" "live"' visible="true">
      <Group DEF="Tray">
        <Shape><PointSet DEF="Mint"><Coordinate point=".5 .2 3"/></PointSet></Shape>
        <Shape><PointSet DEF="Basil"><Coordinate point="3 .2 .5"/></PointSet></Shape>
        <Shape><PointSet DEF="Thyme"><Coordinate point="1.5 .2 1.5"/></PointSet></Shape>
        <Shape><PointSet DEF="Sage"><Coordinate point="3 .2 3"/></PointSet></Shape>
      </Group>
      <VolumePickSensor DEF="Bench" description="Watering zone" enabled="true" sortOrder="ALL"
         objectType='"pots" "live"' matchCriterion="MATCH_EVERY" intersectionType="GEOMETRY">
        <IndexedFaceSet containerField="pickingGeometry" convex="false"
          coordIndex="0 1 2 3 4 5 -1 11 10 9 8 7 6 -1">
          <Coordinate point="0 0 0 4 0 0 4 0 1 1 0 1 1 0 4 0 0 4
                             0 1 0 4 1 0 4 1 1 1 1 1 1 1 4 0 1 4"/>
        </IndexedFaceSet>
        <Group USE="Tray" containerField="pickTarget"/>
      </VolumePickSensor>
    </Layer></LayerSet>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  auto sensor = session->scene().defs.at("Bench");
  auto hits =
      sdk::readField<x3d::core::MFNode>(*sensor, "pickedGeometry").value();
  using Pots = std::set<std::string>;
  Pots water, aisle;
  for (const auto &hit : hits) {
    auto coord = sdk::readField<x3d::core::SFNode>(*hit, "coord").value();
    auto p = sdk::readField<x3d::core::MFVec3f>(*coord, "point").value().at(0);
    (p.x <= 1 || p.z <= 1 ? water : aisle).insert(hit->getDEF());
  }
  std::cout << hits.size() << " candidates, " << water.size()
            << " pots at 125 mL each, " << 125 * water.size() << " mL total\n";
  return hits.size() != 3 || water != Pots{"Mint", "Basil"} ||
         aisle != Pots{"Thyme"};
}
