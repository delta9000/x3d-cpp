// Estimate the angular extent of red lamp reflections in two lane finishes.
// Use a cosine-power lobe in the half-vector angle, clipped at grazing.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  auto lane = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><Material specularColor=".8 .8 .8" shininess=".125"
   specularTextureMapping="oil" shininessTextureMapping="oil">
   <PixelTexture containerField="specularTexture" image="2 1 3 0xFF0000 0xFF8800"/>
   <PixelTexture containerField="shininessTexture" image="2 1 2 0x00FF 0xFF00"/>
 </Material></Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">
   <Coordinate point="0 0 0 1 0 0 1 18 0 0 18 0"/>
   <TextureCoordinate mapping="oil" point="0 0 1 0 1 1 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto id = lane->fullSnapshot().added.at(0);
  const auto &m = lane->extractor().item(id).material;
  if (m.blended() || m.textures.size() != 2)
    return 1;
  const sdk::TextureRef *gloss = nullptr, *tint = nullptr;
  for (const auto &map : m.textures) {
    if (map.texCoordMapping != "oil")
      return 2;
    if (map.slot == sdk::TextureRef::Slot::Specular)
      tint = &map;
    if (map.slot == sdk::TextureRef::Slot::Shininess)
      gloss = &map;
  }
  if (!tint || !gloss || gloss->inlinePixels.numComponents != 2)
    return 3;
  std::array<double, 2> angle{};
  for (int i = 0; i < 2; ++i) {
    double peak = m.phong.specular.r *
                  std::pow(tint->inlinePixels.data.at(3 * i) / 255., 2.2);
    double exponent =
        128 * m.phong.shininess * gloss->inlinePixels.data.at(2 * i + 1) / 255.;
    // Angles above a fixed 40% intensity cutoff. A flat lobe has no crossing.
    if (peak > .4)
      angle[i] = exponent == 0 ? 90
                               : std::acos(std::pow(.4 / peak, 1 / exponent)) *
                                     180 / std::numbers::pi;
  }
  std::cout << "Red reflection half angles " << angle[0] << " and " << angle[1]
            << " degrees\n";
  return !(std::abs(angle[0] - 16.74365) < .001 && angle[1] == 90);
}
