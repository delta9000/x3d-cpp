// Integrate a synthetic air-velocity survey across a diamond-shaped vent.
// Two scans share the hub and diameter. Smoke can hide an arrow on the
// diagnostic overlay without invalidating the anemometer reading.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><IndexedTriangleFanSet index="0 1 2 3 -1 0 3 4 1"
        ccw="false" colorPerVertex="false" normalPerVertex="false">
      <MetadataDouble DEF="Area" containerField="metadata" name="sectorSquareMetres"
          reference="urn:vent:quadrature" value=".5"/>
      <Coordinate point="0 0 0  -1 0 0  0 1 0  1 0 0  0 -1 0"/>
      <TextureCoordinate point=".5 .5  0 .5  .5 1  1 .5  .5 0"/>
      <Normal vector="0 0 1  0 0 1  0 0 1  0 0 1"/>
      <Tangent vector="1 0 0 1  0 -1 0 1  -1 0 0 1  0 1 0 1"/>
      <FloatVertexAttribute name="velocity" numComponents="3"
          value="0 0 0  0 1 3  1 0 2  0 -1 -1  -1 0 -1"/>
      <Color color="0 0 0  0 1 0  0 1 0  1 0 0  1 0 0"/>
      <FogCoordinate depth="0 0 0 1 0"/>
    </IndexedTriangleFanSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto area =
      sdk::readField<x3d::core::MFDouble>(*s->scene().defs.at("Area"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  auto &v = m.vertexAttributes.at(0);
  if (m.ccw || m.indices.size() != 12 || v.components != 3 ||
      v.name != "velocity")
    return 1;
  double flow = 0, crossflow = 0;
  int hidden = 0;
  for (auto i : m.indices) {
    auto t = m.tangents.at(i);
    double axial = m.normals.at(i).z * v.values.at(3 * i + 2);
    flow += area * axial / 3;
    crossflow +=
        area * (v.values.at(3 * i) * t.x + v.values.at(3 * i + 1) * t.y) / 3;
    if ((axial < 0) != (m.colors.at(i).r == 1))
      return 2;
    if (axial < 0 && m.fogDepths.at(i) == 1) {
      if (m.texcoords.at(i).x != 1)
        return 3;
      ++hidden;
    }
  }
  std::cout << "Net flow " << flow << " m^3/s, mean vane speed "
            << crossflow / (4 * area) << " m/s, hidden return corners "
            << hidden << '\n';
  return !(std::abs(flow - 1) < 1e-6 && std::abs(crossflow - 2. / 3) < 1e-6 &&
           hidden == 2);
}
