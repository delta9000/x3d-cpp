// A board game charges for fences around the union of square pasture tiles.
// The recorded contact list can contain several points on the same join.
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <set>
#include <utility>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <CollisionCollection DEF="Farm">
  <MetadataInteger containerField="metadata" name="railsPerSide" value="3" reference="urn:pasture:rules"/>
  <CollidableShape DEF="A" containerField="collidables"><Shape containerField="shape"><Box size="1 .1 1"/></Shape></CollidableShape>
  <CollidableShape DEF="B" containerField="collidables" translation="1 0 0"><Shape containerField="shape"><Box size="1 .1 1"/></Shape></CollidableShape>
  <CollidableShape DEF="C" containerField="collidables" translation="1 0 1"><Shape containerField="shape"><Box size="1 .1 1"/></Shape></CollidableShape>
 </CollisionCollection>
 <Script><field name="joins" type="MFNode" accessType="initializeOnly">
  <Contact DEF="First" position=".5 0 -.2"><CollidableShape USE="A" containerField="geometry1"/><CollidableShape USE="B" containerField="geometry2"/></Contact>
  <Contact DEF="Reverse" position=".5 0 .2"><CollidableShape USE="B" containerField="geometry1"/><CollidableShape USE="A" containerField="geometry2"/></Contact>
  <Contact DEF="Last" position="1 0 .5"><CollidableShape USE="B" containerField="geometry1"/><CollidableShape USE="C" containerField="geometry2"/></Contact>
 </field></Script>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  const auto &farm =
      dynamic_cast<const xn::CollisionCollection &>(*doc.scene.defs.at("Farm"));
  const auto &tiles = farm.getCollidables();
  const auto rate =
      dynamic_cast<const xn::MetadataInteger &>(*farm.getMetadata())
          .getValue()
          .at(0);
  const auto &defs = doc.scene.defs;
  const x3d::core::MFNode joins{defs.at("First"), defs.at("Reverse"),
                                defs.at("Last")};
  std::set<std::pair<int, int>> interior;
  for (const auto &node : joins) {
    const auto &hit = dynamic_cast<const xn::Contact &>(*node);
    auto a = std::ranges::find(tiles, hit.getGeometry1());
    auto b = std::ranges::find(tiles, hit.getGeometry2());
    if (a == tiles.end() || b == tiles.end() || a == b)
      return 1;
    interior.emplace(std::min(a, b) - tiles.begin(),
                     std::max(a, b) - tiles.begin());
  }
  const auto rails = rate * (4 * tiles.size() - 2 * interior.size());
  std::cout << joins.size() << " contacts, " << interior.size()
            << " shared edges, " << rails << " fence rails\n";
  return !(joins.size() == 3 && interior.size() == 2 && rails == 24);
}
