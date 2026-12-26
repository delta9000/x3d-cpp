// Proof a children's fraction puzzle. A printed square splits into two
// quarter pieces and a reversible half. The printer lists one cut clockwise.
#include "x3d/sdk.hpp"
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto tiles = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape>
    <Appearance><FillProperties hatched="false">
      <MetadataInteger DEF="Board" name="side" reference="urn:puzzle:cm" value="8" containerField="metadata"/>
    </FillProperties></Appearance>
    <TriangleSet2D solid="true" vertices="0 0 4 4 8 0   8 0 8 8 4 4"/>
  </Shape>
  <Shape>
    <Appearance><FillProperties hatched="true" hatchStyle="4"/></Appearance>
    <TriangleSet2D solid="false" vertices="0 0 8 8 0 8"/>
  </Shape></Scene></X3D>)";
  auto game = sdk::RuntimeSession::create(
      sdk::parseDocument(tiles, sdk::Encoding::XML));
  auto side = sdk::readField<x3d::core::MFInt32>(
                  *game->scene().defs.at("Board"), "value")
                  .value()
                  .at(0);
  float front = 0, reverse = 0;
  int quarters = 0;
  for (auto id : game->fullSnapshot().added) {
    const auto &item = game->extractor().item(id);
    const auto &m = *item.mesh;
    const auto &ink = item.material.fill;
    if (!ink.filled || m.solid == ink.hatched)
      return 1;
    for (size_t i = 0; i < m.indices.size(); i += 3) {
      auto a = m.positions.at(m.indices.at(i)),
           b = m.positions.at(m.indices.at(i + 1)),
           c = m.positions.at(m.indices.at(i + 2));
      auto area = ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
      if (area <= 0)
        return 2;
      front += area;
      if (!m.solid)
        reverse += area;
      if (!ink.hatched && 4 * area == side * side)
        ++quarters;
    }
  }
  std::cout << quarters << " plain quarters, " << front << " cm^2 face up, "
            << reverse << " cm^2 reversible\n";
  return !(quarters == 2 && front == 64 && reverse == 32);
}
