// Place transfer labels on a shopping district's walking map. Two elevated
// passages touch the same pixel east of the atrium but occupy different floors.
#include "x3d/sdk.hpp"
#include <iostream>
#include <map>
namespace sdk = x3d::sdk;
int main() {
  auto map = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape><IndexedLineSet coordIndex="0 1 2 3 -1 4 1 5 6 -1" colorPerVertex="false">
    <MetadataFloat DEF="Pad" name="labelClearance" reference="urn:pedway:px" containerField="metadata" value="3"/>
    <Coordinate point="-20 0 0  0 0 0  10 10 0  20 0 0  0 -20 0  10 -10 0  20 0 0"/>
    <Normal vector="-1 0 0  0 1 0  0 1 0  1 0 0  0 -1 0  0 -1 0  1 0 0"/>
    <FloatVertexAttribute name="radius" numComponents="1" value="2 5 2 2 3 2 3"/>
    <Color color="1 0 0  0 0 1"/>
  </IndexedLineSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto gap =
      sdk::readField<x3d::core::MFFloat>(*map->scene().defs.at("Pad"), "value")
          .value()
          .at(0);
  const auto id = map->fullSnapshot().added.at(0);
  const auto &m = *map->extractor().item(id).mesh;
  const auto &radius = m.vertexAttributes.at(0);
  if (radius.name != "radius" || radius.components != 1 ||
      m.indices.size() != 12)
    return 1;
  std::map<unsigned, unsigned> routes;
  for (auto i : m.indices)
    routes[m.sourceCoordIndex.at(i)] |= m.colors.at(i).r == 1 ? 1u : 2u;
  int labels = 0;
  float x = 0, y = 0;
  for (auto i : m.indices) {
    auto &mask = routes.at(m.sourceCoordIndex.at(i));
    if (mask != 3)
      continue;
    mask = 0;
    ++labels;
    const auto p = m.positions.at(i), n = m.normals.at(i);
    x = p.x + n.x * (radius.values.at(i) + gap);
    y = p.y + n.y * (radius.values.at(i) + gap);
  }
  std::cout << labels << " transfer label at (" << x << ", " << y << ") px\n";
  return !(labels == 1 && x == 0 && y == 8 && routes.size() == 7 &&
           routes.at(3) == 1 && routes.at(6) == 2);
}
