// Compare free expansion of two composite test coupons under the same heat
// step. Temperatures are per corner. Each coupon has its own fibre frame.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><QuadSet normalPerVertex="false">
      <MetadataDouble DEF="CTE" containerField="metadata" name="ppmPerKelvin"
          reference="urn:coupon:axial-transverse" value="2 30"/>
      <Coordinate point="0 0 0  .1 0 0  .1 .02 0  0 .02 0
                         0 .03 0  .1 .03 0  .1 .05 0  0 .05 0"/>
      <Normal vector="0 0 1  0 0 1"/>
      <Tangent vector="1 0 0 1  .6 .8 0 -1"/>
      <FloatVertexAttribute name="deltaK" numComponents="1" value="20 40 40 20 20 40 40 20"/>
    </QuadSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto cte =
      sdk::readField<x3d::core::MFDouble>(*s->scene().defs.at("CTE"), "value")
          .value();
  const auto id = s->fullSnapshot().added.at(0);
  const auto &mesh = *s->extractor().item(id).mesh;
  const auto &heat = mesh.vertexAttributes.at(0);
  if (heat.name != "deltaK" || heat.components != 1 ||
      mesh.indices.size() != 12)
    return 1;

  // Average over the two equal-area triangles. Project the principal
  // thermal strains into the long (X) axis of the coupon.
  std::array<double, 2> microns{};
  for (auto i : mesh.indices) {
    auto n = mesh.normals.at(i);
    auto t = mesh.tangents.at(i);
    auto transverseX = t.w * (n.y * t.z - n.z * t.y);
    auto ply = mesh.sourceNormalIndex.at(i);
    if (ply != mesh.sourceCoordIndex.at(i) / 4)
      return 2;
    double alpha =
        cte.at(0) * t.x * t.x + cte.at(1) * transverseX * transverseX;
    microns.at(ply) += .1 * alpha * heat.values.at(i) / 6;
  }
  std::cout << "Free expansion in micrometres, straight " << microns[0]
            << ", bias " << microns[1] << '\n';
  // 30 K mean on both coupons. The bias coupon has 64% transverse weight.
  return !(std::abs(microns[0] - 6) < 1e-4 &&
           std::abs(microns[1] - 59.76) < 1e-4);
}
