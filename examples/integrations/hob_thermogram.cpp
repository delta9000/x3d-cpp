// Register a rotated infrared image against burner numbers on a cooktop.
// Each corner of the mesh is a sample location over one ring.
#include "x3d/sdk.hpp"

#include <array>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto hob =
      R"(<X3D profile="Full" version="4.0"><Scene><Shape><Appearance>
    <PhysicalMaterial baseTextureMapping="labels" emissiveTextureMapping="heat"
                      emissiveColor="1 .2 0" metallic="0">
      <PixelTexture containerField="baseTexture" image="2 2 1 1 2 3 4"/>
      <PixelTexture containerField="emissiveTexture" image="2 2 1 175 211 22 22"/>
    </PhysicalMaterial>
    <MultiTextureTransform>
      <TextureTransform mapping="heat" center="-.5 -.5" rotation="1.570796327"/>
      <TextureTransform mapping="labels"/>
    </MultiTextureTransform>
  </Appearance>
  <IndexedTriangleSet index="0 1 2 0 2 3">
    <Coordinate point="0 0 0 .3 0 0 .3 .3 0 0 .3 0"/>
    <MultiTextureCoordinate>
      <TextureCoordinate mapping="labels" point=".25 .25 .75 .25 .75 .75 .25 .75"/>
      <TextureCoordinate mapping="heat" point=".75 .25 .25 .25 .25 .75 .75 .75"/>
    </MultiTextureCoordinate>
  </IndexedTriangleSet></Shape></Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(hob, sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto &item = s->extractor().item(frame.added.front());
  const auto &m = *item.mesh;
  const auto &maps = item.material.textures;
  if (m.indices.size() != 6 || maps.size() != 2 ||
      maps[0].slot != sdk::TextureRef::Slot::BaseColor ||
      maps[1].slot != sdk::TextureRef::Slot::Emissive ||
      maps[0].channel == maps[1].channel)
    return 1;
  // The SDK has baked the named transforms. Use the returned channels,
  // which can exceed the number of input coordinate sets.
  std::array<int, 4> degrees{};
  int duplicates = 0;
  for (auto i : m.indices) {
    auto sample = [&](const sdk::TextureRef &map) {
      auto uv = m.texcoordSets.at(map.channel).at(i);
      return map.inlinePixels.data.at(2 * int(2 * uv.y) + int(2 * uv.x));
    };
    const auto label = sample(maps[0]);
    auto &temp = degrees.at(label - 1);
    if (temp && temp != sample(maps[1]))
      return 1;
    duplicates += temp != 0;
    // The synthetic detector reports 1 °C per count.
    temp = sample(maps[1]);
  }
  std::cout << "Ring temperatures";
  for (auto c : degrees)
    std::cout << " " << c << " °C";
  std::cout << " from " << m.texcoordSets.size() << " UV channels\n";
  return degrees == std::array{22, 211, 22, 175} && duplicates == 2 ? 0 : 1;
}
