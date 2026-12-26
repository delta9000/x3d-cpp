// Measure the dark veneer on a triangular inlay. Two UV layouts cut
// the same triangle from opposite ends of a striped stock sheet.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  auto bench = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><Material DEF="Stock" diffuseTextureMapping="flipped">
   <PixelTexture containerField="diffuseTexture" image="2 1 3 0x231100 0xEEDDAA">
     <TextureProperties magnificationFilter="NEAREST_PIXEL"/>
   </PixelTexture>
 </Material></Appearance><IndexedFaceSet coordIndex="0 1 2 -1">
   <Coordinate point="0 0 0 .4 0 0 0 .2 0"/>
   <MultiTextureCoordinate>
     <TextureCoordinate mapping="straight" point="0 0 1 0 0 1"/>
     <TextureCoordinate mapping="flipped" point="1 0 0 0 1 1"/>
   </MultiTextureCoordinate>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto id = bench->fullSnapshot().added.at(0);
  auto darkArea = [&] {
    const auto &cut = bench->extractor().item(id);
    const auto &map = cut.material.textures.at(0);
    if (!cut.mesh || map.slot != sdk::TextureRef::Slot::Diffuse ||
        map.inlinePixels.width != 2)
      return -1.;
    const auto &uv = cut.mesh->texcoordSets.at(map.channel);
    // The stripe boundary bisects two edges. The lone vertex on one
    // side gets a similar triangle of one quarter the original area.
    int dark = 0;
    for (auto i : cut.mesh->indices) {
      auto s = uv.at(i).x;
      dark += map.inlinePixels.data.at(s < .5f ? 0 : 3) < 128;
    }
    if (dark != 1 && dark != 2)
      return -1.;
    auto size = bench->extractor().sceneWorldBounds().size();
    return 5000. * size.x * size.y * (dark == 1 ? .25 : .75);
  };
  auto flipped = darkArea();
  if (bench->context().writeField(
          bench->scene().defs.at("Stock").get(), "diffuseTextureMapping",
          std::string("missing")) != sdk::FieldWriteResult::Ok)
    return 1;
  bench->tick(1);
  auto change = bench->delta();
  auto fallback = darkArea();
  std::cout << "Dark veneer " << flipped << " cm^2, fallback " << fallback
            << " cm^2\n";
  return !(change.updatedMaterial.size() == 1 &&
           std::abs(flipped - 100) < .001 && std::abs(fallback - 300) < .001);
}
