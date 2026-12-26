// Check the four status lamps on a steam room control panel after a GLB
// handoff. A cloud of steam washes out the upper-right lamp's contrast.
#include "x3d/sdk.hpp"
#include <cstdint>
#include <iostream>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><PhysicalMaterial metallic="0"/></Appearance>
      <QuadSet colorPerVertex="false">
        <MetadataFloat DEF="Reader" containerField="metadata" name="minContrast"
            reference="urn:panel:reader" value=".5"/>
        <Coordinate point="0 0 0  .2 0 0  .2 .2 0  0 .2 0"/>
        <Color color="1 0 0  .25 0 0  1 0 0  .5 0 0"/>
        <TextureCoordinate point=".25 .25  .75 .25  .75 .75  .25 .75"/>
        <FogCoordinate depth="0 0 .75 0"/>
      </QuadSet>
    </Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto threshold =
      sdk::readField<x3d::core::MFFloat>(*s->scene().defs.at("Reader"), "value")
          .value()
          .at(0);
  auto mask = [&](const sdk::MeshData &m) {
    int bits = 0;
    for (auto i : m.indices) {
      auto uv = m.texcoords.at(i);
      int cell = (uv.x > .5) + 2 * (uv.y > .5);
      float steam = m.fogDepths.empty() ? 0 : m.fogDepths.at(i);
      if (m.colors.at(i).r * (1 - steam) >= threshold)
        bits |= 1 << cell;
    }
    return bits;
  };
  auto frame = s->fullSnapshot();
  const auto &before = *s->extractor().item(frame.added.at(0)).mesh;
  auto glb = sdk::writeGlb(s->extractor(), frame.added);
  auto bytes = reinterpret_cast<const std::uint8_t *>(glb.data());
  auto imported = sdk::importGltf({bytes, glb.size()}, "panel.glb", "", {});
  auto proof = sdk::RuntimeSession::create(std::move(imported.document));
  auto id = proof->fullSnapshot().added.at(0);
  auto &after = *proof->extractor().item(id).mesh;
  std::cout << "Lamp mask " << mask(before) << " in steam, " << mask(after)
            << " after GLB, retained depths " << after.fogDepths.size() << '\n';
  return !(mask(before) == 5 && mask(after) == 13 && after.fogDepths.empty());
}
