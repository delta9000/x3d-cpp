// Preview the red channel of a two-sided velvet pennant in stage haze.
// The triangular cuts have different nap directions across their seam.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><IndexedTriangleSet index="0 1 2  2 1 3" solid="false"
        ccw="false" colorPerVertex="false" normalPerVertex="false">
      <MetadataFloat DEF="Lining" containerField="metadata" name="backGain"
          reference="urn:stage:velvet" value=".25"/>
      <Coordinate point="0 0 0  0 1 0  2 0 0  2 1 0"/>
      <Normal vector="0 0 1  0 0 1"/>
      <Tangent vector="1 0 0 1  0 1 0 1"/>
      <Color color="1 0 0  .5 0 0  .25 0 0  1 0 0"/>
      <FogCoordinate depth="0 0 .5 1"/>
    </IndexedTriangleSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const float gain =
      sdk::readField<x3d::core::MFFloat>(*s->scene().defs.at("Lining"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &item = s->extractor().item(id);
  const auto &m = *item.mesh;
  if (m.ccw || m.solid || item.material.doubleSided || m.indices.size() != 6)
    return 1;
  // A simple vertex shader with horizontal key light and black haze.
  // Average over the two equal cuts, including both seam contributions.
  auto red = [&](int viewZ) {
    double total = 0;
    for (auto i : m.indices) {
      auto t = m.tangents.at(i);
      double nap = .5 + .5 * t.x * t.x;
      auto side = m.normals.at(i).z * viewZ > 0 ? 1.f : gain;
      total += side * nap * m.colors.at(i).r * (1 - m.fogDepths.at(i));
    }
    return total / m.indices.size();
  };
  std::cout << "Red signal, face " << red(1) << ", lining " << red(-1) << '\n';
  // Seam samples contribute .5 and .125 on each cut. The tip vanishes.
  return !(std::abs(red(1) - 1.9375 / 6) < 1e-6 &&
           std::abs(red(-1) - 1.9375 / 24) < 1e-6);
}
