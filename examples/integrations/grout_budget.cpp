// Estimate joint filler for two terrazzo repairs. Width and depth vary
// linearly between survey stations. The second seam tapers to a closed tip.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto floor = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><IndexedLineSet coordIndex="2 0 1 -1 4 3 -1">
    <Coordinate point="5 0 0  10 0 0  0 0 0  3 6 0  0 2 0"/>
    <FloatVertexAttribute name="widthDepthMM" numComponents="2" value="4 3  2 6  2 6  0 4  2 4">
      <MetadataInteger DEF="Tube" containerField="metadata" name="capacity" value="75" reference="urn:grout:ml"/>
    </FloatVertexAttribute>
 </IndexedLineSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto tube = sdk::readField<x3d::core::MFInt32>(
                  *floor->scene().defs.at("Tube"), "value")
                  .value()
                  .at(0);
  auto id = floor->fullSnapshot().added.at(0);
  const auto &m = *floor->extractor().item(id).mesh;
  const auto &section = m.vertexAttributes.at(0);
  if (section.components != 2 || section.name != "widthDepthMM" ||
      m.indices.size() != 6)
    return 1;
  double ml = 0, endpointEstimate = 0;
  for (size_t k = 0; k < m.indices.size(); k += 2) {
    auto i = m.indices.at(k), j = m.indices.at(k + 1);
    auto a = m.positions.at(i), b = m.positions.at(j);
    double length = std::hypot(b.x - a.x, b.y - a.y);
    const auto &v = section.values;
    double w = v.at(2 * i), h = v.at(2 * i + 1), u = v.at(2 * j),
           d = v.at(2 * j + 1);
    // Simpson's rule integrates the quadratic section exactly. One metre
    // times one square millimetre fills one millilitre.
    ml += length * (w * h + (w + u) * (h + d) + u * d) / 6;
    endpointEstimate += length * (w * h + u * d) / 2;
  }
  auto tubes = std::ceil(ml / tube);
  std::cout << ml << " mL in " << tubes << " tubes, endpoints miss "
            << ml - endpointEstimate << " mL\n";
  return !(ml == 150 && endpointEstimate == 140 && tubes == 2 &&
           std::ceil((ml + 1) / tube) == 3);
}
