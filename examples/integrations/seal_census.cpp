// Count tagged seals visible in either aerial survey volume. Each volume
// is a closed tetrahedron. The overlap must not inflate the census.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="50 0 -12" scale="10 10 10">
      <PickableGroup DEF="Survey" objectType='"aerial"'>
        <Shape><IndexedTriangleSet index="0 2 1 0 1 3 0 3 2 1 2 3">
          <Coordinate DEF="Footprint" point="0 0 0  4 0 0  0 4 0  0 0 4"/>
        </IndexedTriangleSet></Shape>
        <Transform translation="2 0 0">
          <Shape><IndexedTriangleSet index="0 2 1 0 1 3 0 3 2 1 2 3">
            <Coordinate USE="Footprint"/>
          </IndexedTriangleSet></Shape>
        </Transform>
      </PickableGroup>
      <PointPickSensor DEF="Tags" description="Shore transect" enabled="true"
        objectType='"aerial" "shore"' matchCriterion="MATCH_ANY" sortOrder="ALL_SORTED" intersectionType="GEOMETRY">
        <PointSet containerField="pickingGeometry">
          <Coordinate DEF="Locations" point="5.5 .2 .5  4.5 .2 .5  3.5 .2 .5  2.5 .2 .5  1.5 .2 .5  .5 .2 .5"/>
        </PointSet>
        <PickableGroup USE="Survey" containerField="pickTarget"/>
      </PointPickSensor>
    </Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  const auto &defs = session->scene().defs;
  auto tags = sdk::readField<x3d::core::MFVec3f>(*defs.at("Locations"), "point")
                  .value();
  auto seen =
      sdk::readField<x3d::core::MFVec3f>(*defs.at("Tags"), "pickedPoint")
          .value();
  // Independent count from the planes x + y + z = 4 and 6 in local units.
  int sightings = 0;
  std::vector<float> unique, observed;
  for (auto p : tags) {
    bool west = p.x + p.y + p.z < 4, east = p.x > 2 && p.x + p.y + p.z < 6;
    sightings += int(west) + int(east);
    if (west || east)
      unique.push_back(p.x);
  }
  for (auto p : seen)
    observed.push_back(p.x);
  std::ranges::sort(unique);
  std::ranges::sort(observed);
  std::cout << sightings << " sightings of " << seen.size() << " seals, "
            << tags.size() - seen.size() << " unseen\n";
  return sightings != 6 || observed != unique || seen.size() != 5;
}
