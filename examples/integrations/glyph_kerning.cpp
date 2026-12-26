// A type designer overlays red and blue proofs of two facing glyph stems.
// Estimate how far the second glyph can move left after horizontal ink spread.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <map>
namespace sdk = x3d::sdk;
int main() {
  auto proof = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><LineSet vertexCount="3 3">
   <MetadataInteger DEF="Gap" name="minimumWhite" containerField="metadata" reference="urn:font:units" value="12"/>
   <Coordinate point="420 0 0  440 300 0  400 600 0   490 600 0  470 300 0  480 0 0"/>
   <Color color="1 0 0  1 0 0  1 0 0   0 0 1  0 0 1  0 0 1"/>
   <Normal vector="1 0 0  1 0 0  1 0 0   -1 0 0  -1 0 0  -1 0 0"/>
   <FloatVertexAttribute name="spread" numComponents="1" value="4 6 8  6 5 4"/>
 </LineSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto white = sdk::readField<x3d::core::MFInt32>(
                         *proof->scene().defs.at("Gap"), "value")
                         .value()
                         .at(0);
  const auto id = proof->fullSnapshot().added.at(0);
  const auto &m = *proof->extractor().item(id).mesh;
  const auto &ink = m.vertexAttributes.at(0);
  if (m.indices.size() != 8 || ink.name != "spread" || ink.components != 1)
    return 1;
  std::map<float, float> red, blue;
  // Row order is opposite on the two outlines. Shared joints count only once.
  for (auto i : m.indices) {
    auto p = m.positions.at(i);
    auto &edge = m.colors.at(i).r == 1 ? red : blue;
    edge[p.y] = p.x + m.normals.at(i).x * ink.values.at(i);
  }
  if (red.size() != 3 || blue.size() != 3)
    return 2;
  float clearance = blue.at(0) - red.at(0), row = 0;
  for (auto [y, x] : red) {
    const float gap = blue.at(y) - x;
    if (gap < clearance) {
      clearance = gap;
      row = y;
    }
  }
  auto kern = white - clearance;
  std::cout << "Kern " << kern << " font units, limiting row " << row << "\n";
  return !(kern == -7 && row == 300 && clearance + kern == 12 &&
           clearance + kern - 1 < white);
}
