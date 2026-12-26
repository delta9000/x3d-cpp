// Register two telescope plates taken six minutes apart. Their image axes
// differ by a quarter turn. A haze gradient masks one corner of the second.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto pair = R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><IndexedFaceSet coordIndex="0 1 2 3 -1 1 4 5 2 -1" normalPerVertex="false" normalIndex="1 0">
  <MetadataDouble DEF="Scale" name="arcsecPerPixel" reference="urn:comet:plates" value="1.5" containerField="metadata"/>
  <Coordinate point="0 0 0  1 0 0  1 1 0  0 1 0  2 0 0  2 1 0"/>
  <Normal vector="0 0 1  0 0 1"/>
  <Tangent vector="0 1 0 1  1 0 0 1"/>
  <FloatVertexAttribute name="offsetPx" numComponents="2" value="4 2  2 2  2 2  4 2  6 2  6 2"/>
  <FogCoordinate depth="0 0 0 0 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(pair, sdk::Encoding::XML));
  auto scale =
      sdk::readField<x3d::core::MFDouble>(*s->scene().defs.at("Scale"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  const auto &a = m.vertexAttributes.at(0);
  if (!m.hasTangents || a.name != "offsetPx" || a.components != 2 ||
      m.indices.size() != 12)
    return 1;
  // Interpolate the registration offsets at each telescope pointing.
  auto observe = [&](float x, float y, double east, double north,
                     bool obscured = false) {
    auto hit = s->context().pick({{x, y, 1}, {0, 0, -1}});
    if (!hit.hit)
      return false;
    auto b = hit.barycentric;
    double dx = 0, dy = 0, haze = 0;
    size_t corner = 3 * hit.triangleIndex;
    for (float w : {b.x, b.y, b.z}) {
      auto i = m.indices.at(corner++);
      auto t = m.tangents.at(i);
      auto u = a.values.at(2 * i), v = a.values.at(2 * i + 1);
      dx += w * (t.x * u - t.y * v * t.w);
      dy += w * (t.y * u + t.x * v * t.w);
      haze += w * m.fogDepths.at(i);
    }
    if ((haze > .5) != obscured)
      return false;
    if (obscured)
      std::cout << "Masked at " << 100 * haze << "% haze, ";
    std::cout << dx * scale << " east, " << dy * scale << " north (arcsec)\n";
    return std::abs(dx * scale - east) < 1e-6 &&
           std::abs(dy * scale - north) < 1e-6;
  };
  return !(observe(.5f, .25f, 4.5, 3) && observe(1.5f, .25f, -3, 6) &&
           observe(1.875f, .875f, -3, 8.25, true));
}
