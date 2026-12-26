// Time two 60 m paddling lanes with opposite headings in a straight canal.
// A second tide snapshot can make the upstream leg impossible.
#include "x3d/sdk.hpp"
#include <iostream>
#include <optional>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><IndexedTriangleStripSet index="0 1 2 3 -1 7 6 5 4">
      <MetadataFloat DEF="Pace" containerField="metadata" name="stillWaterMps"
          reference="urn:canoe:pace" value="3"/>
      <Coordinate point="0 0 0  0 0 2  60 0 0  60 0 2
                         0 0 3  0 0 5  60 0 3  60 0 5"/>
      <Tangent vector="1 0 0 1  1 0 0 1  1 0 0 1  1 0 0 1
                     -1 0 0 1 -1 0 0 1 -1 0 0 1 -1 0 0 1"/>
      <FloatVertexAttribute DEF="Tide" name="eastMps" numComponents="1"
          value="1 1 1 1 1 1 1 1"/>
    </IndexedTriangleStripSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto pace =
      sdk::readField<x3d::core::MFFloat>(*s->scene().defs.at("Pace"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  auto race = [&](const sdk::MeshData &m) -> std::optional<double> {
    double seconds = 0;
    // Each strip has uniform current. Take a long edge of its first triangle.
    for (int start : {0, 6}) {
      auto a = m.indices.at(start), b = m.indices.at(start + 2);
      auto east = m.tangents.at(a).x;
      auto speed = pace + east * m.vertexAttributes.at(0).values.at(a);
      if (speed <= 0)
        return {};
      seconds += east * (m.positions.at(b).x - m.positions.at(a).x) / speed;
    }
    return seconds;
  };
  auto before = s->extractor().item(id).mesh;
  if (race(*before) != 45)
    return 1;
  auto *tide = s->scene().defs.at("Tide").get();
  if (s->context().writeField(tide, "value", x3d::core::MFFloat(8, 3.f)) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  s->tick(1);
  if (s->delta().updatedGeometry.size() != 1)
    return 3;
  auto after = race(*s->extractor().item(id).mesh);
  std::cout << "Round trip " << race(*before).value() << " s, return blocked "
            << !after << '\n';
  return after.has_value() || race(*before) != 45;
}
