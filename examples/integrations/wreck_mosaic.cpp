// Match three survey pins on a submerged wreck to an unequal-resolution
// photo mosaic. Flag records obscured by sediment for a second pass.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><IndexedQuadSet index="2 4 5 3  0 2 3 1">
      <Coordinate point="0 0 0  0 1 0  1 0 0  1 1 0  2 0 0  2 1 0"/>
      <TextureCoordinate point="0 0  0 1  .25 0  .25 1  1 0  1 1">
        <MetadataInteger DEF="Atlas" containerField="metadata" name="columns"
            reference="urn:dive:mosaic" value="64"/>
      </TextureCoordinate>
      <FogCoordinate depth="0 0 .5 .5 1"/>
    </IndexedQuadSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const int width =
      sdk::readField<x3d::core::MFInt32>(*s->scene().defs.at("Atlas"), "value")
          .value()
          .at(0);
  const auto id = s->fullSnapshot().added.at(0);
  auto &mesh = *s->extractor().item(id).mesh;
  int rescan = 0;
  struct Pin {
    float x;
    int column;
  };
  for (auto pin : {Pin{.5f, 8}, Pin{1, 16}, Pin{1.75f, 52}}) {
    auto hit = s->context().pick({{pin.x, .875f, 1}, {0, 0, -1}});
    if (!hit.hit || hit.triangleIndex >= 4)
      return 1;
    // UV is reported directly. Reconstruct the local haze in index order.
    auto haze = [&](int i) {
      return mesh.fogDepths.at(mesh.indices.at(3 * hit.triangleIndex + i));
    };
    auto b = hit.barycentric;
    double depth = b.x * haze(0) + b.y * haze(1) + b.z * haze(2);
    int column = static_cast<int>(hit.texCoord.x * width);
    std::cout << "Column " << column << ", haze " << 100 * depth << "%\n";
    if (column != pin.column || !(std::abs(depth - .5 * pin.x) < 1e-6))
      return 2;
    rescan += depth > .5; // The shared seam is still acceptable.
  }
  return rescan != 1;
}
