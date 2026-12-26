// Estimate cross-track registration errors for two sectors of a fisheye
// camera target. The tangent of each sector follows its scan direction.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><TriangleFanSet fanCount="4" ccw="false"
        colorPerVertex="false" normalPerVertex="false">
      <Coordinate point="0 0 0  -1 0 0  0 1 0  1 0 0"/>
      <Normal vector="0 0 1  0 0 1"/>
      <Tangent vector="1 0 0 1  0 1 0 1"/>
      <TextureCoordinate point=".5 .5  .25 .5  .5 .75  .75 .5">
        <MetadataInteger DEF="Size" containerField="metadata" name="pixelsPerSide"
            reference="urn:camera:target" value="1000"/>
      </TextureCoordinate>
      <Color color="0 1 0  0 1 0  0 1 0  1 0 0"/>
      <FogCoordinate depth="0 0 .5 0"/>
      <FloatVertexAttribute name="sensorXY" numComponents="2"
          value="501 502  251 500  504 753  770 501"/>
    </TriangleFanSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  int size =
      sdk::readField<x3d::core::MFInt32>(*s->scene().defs.at("Size"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  auto &pixel = m.vertexAttributes.at(0);
  if (m.ccw || m.indices.size() != 6 || pixel.components != 2 ||
      pixel.name != "sensorXY")
    return 1;
  std::array<double, 2> offset{}, weight{};
  for (auto i : m.indices) {
    auto sector = m.sourceNormalIndex.at(i);
    auto t = m.tangents.at(i);
    auto uv = m.texcoords.at(i);
    auto dx = pixel.values.at(2 * i) - uv.x * size;
    auto dy = pixel.values.at(2 * i + 1) - uv.y * size;
    // Reject red outliers and downweight mist on the lens.
    double w = m.colors.at(i).g * (1 - m.fogDepths.at(i));
    offset.at(sector) += w * t.w * m.normals.at(i).z * (t.x * dy - t.y * dx);
    weight.at(sector) += w;
  }
  if (weight[0] != 2.5 || weight[1] != 1.5)
    return 2;
  double left = offset[0] / weight[0], right = offset[1] / weight[1];
  std::cout << "Cross-track offset " << left << " px left, " << right
            << " px right\n";
  return !(std::abs(left - 1.4) < 1e-6 && right == -2);
}
