// Bound the orange area on a wharf inspection plate when spray obscures
// a corner. Binary vertex classifications interpolate linearly across steel.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><TriangleSet colorPerVertex="false">
      <MetadataFloat DEF="Camera" containerField="metadata" name="maxVeil"
          reference="urn:wharf:classifier" value=".75"/>
      <Coordinate point="0 0 0  1 0 0  0 1 0   1 0 0  1 1 0  0 1 0"/>
      <Color color="0 0 1  0 0 1  1 .25 0  0 0 1  1 .25 0  1 .25 0"/>
      <FogCoordinate depth=".25 0 .75  0 1 .75"/>
    </TriangleSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto limit =
      sdk::readField<x3d::core::MFFloat>(*s->scene().defs.at("Camera"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  if (m.indices.size() != 6)
    return 1;
  // The 50% isoline connects edge midpoints. One positive corner
  // contributes a quarter of its triangle, two contribute three quarters.
  constexpr std::array<double, 4> fraction{0, .25, .75, 1};
  double low = 0, high = 0;
  for (std::size_t j = 0; j < m.indices.size(); j += 3) {
    auto a = m.positions.at(m.indices.at(j));
    auto b = m.positions.at(m.indices.at(j + 1));
    auto c = m.positions.at(m.indices.at(j + 2));
    double area =
        .5 * std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y));
    int orange = 0, missing = 0;
    for (auto k = j; k < j + 3; ++k) {
      auto i = m.indices.at(k);
      if (m.fogDepths.at(i) > limit)
        ++missing;
      else
        orange += m.colors.at(i).r > m.colors.at(i).b;
    }
    low += area * fraction.at(orange);
    high += area * fraction.at(orange + missing);
  }
  std::cout << "Rust estimate from " << low << " to " << high << " m^2\n";
  return !(low == .25 && high == .5);
}
