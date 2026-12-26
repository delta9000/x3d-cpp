// Map pinholes in a moving polymer web to a mirrored inspection raster.
// Red flags are automated detections. Fog depth models lens condensation.
#include "x3d/sdk.hpp"
#include <iostream>
#include <set>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><TriangleStripSet stripCount="6" normalPerVertex="false"
        solid="false" ccw="false" colorPerVertex="false">
      <Coordinate point="0 0 0  0 1 0  1 0 0  1 1 0  2 0 0  2 1 0"/>
      <TextureCoordinate point=".875 0 .875 1 .5 0 .5 1 .125 0 .125 1"/>
      <Color color="0 1 0  0 1 0  1 0 0  0 1 0  1 0 0  0 1 0"/>
      <FogCoordinate depth="0 0 .25 .25 .75 .75"/>
      <FloatVertexAttribute name="diameter" numComponents="1" value="20 60 100 40 130 60">
        <MetadataInteger DEF="Limit" containerField="metadata" name="maxMicrons"
            reference="urn:web:inspection" value="60"/>
      </FloatVertexAttribute>
    </TriangleStripSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto limit =
      sdk::readField<x3d::core::MFInt32>(*s->scene().defs.at("Limit"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  auto &diameter = m.vertexAttributes.at(0);
  if (m.solid || m.ccw || diameter.name != "diameter" ||
      diameter.components != 1)
    return 1;
  std::set<unsigned> seen;
  int front = -1, back = -1, flagged = 0;
  for (auto i : m.indices) {
    if (m.normals.at(i).z != 1 ||
        (diameter.values.at(i) > limit) != (m.colors.at(i).r == 1))
      return 2;
    if (!seen.insert(m.sourceCoordIndex.at(i)).second || m.colors.at(i).r == 0)
      continue;
    ++flagged;
    // Route obscured samples to the opposite camera, reversing column order.
    auto column = static_cast<int>(8 * m.texcoords.at(i).x);
    if (m.fogDepths.at(i) > .5)
      back = 7 - column;
    else
      front = column;
  }
  std::cout << flagged << " pinholes over " << limit << " um, front column "
            << front << ", reverse column " << back << '\n';
  return !(m.indices.size() == 12 && seen.size() == 6 && flagged == 2 &&
           front == 4 && back == 6);
}
