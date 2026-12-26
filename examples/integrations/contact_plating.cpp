// Estimate red glint from four equally sized patches of a worn connector.
// The host uses a Schlick preview under uniform indirect illumination.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
  <X3D profile="Full" version="4.0"><Scene><Shape><Appearance>
    <PhysicalMaterial baseColor=".92 .68 .28" metallic="1" roughness=".5"
      occlusionStrength=".5" metallicRoughnessTextureMapping="wear"
      occlusionTextureMapping="wear">
      <PixelTexture DEF="ORM" containerField="metallicRoughnessTexture"
        description="Visibility, roughness, metal" image="4 1 3 0xff33ff 0xffff00 0x0033ff 0x00ff00"/>
      <PixelTexture USE="ORM" containerField="occlusionTexture"/>
    </PhysicalMaterial>
  </Appearance><Rectangle2D size=".008 .002"/></Shape></Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  auto &m = session->extractor().item(frame.added.front()).material;
  if (m.model != sdk::MaterialModel::Physical || m.textures.size() != 2)
    return 1;
  using Slot = sdk::TextureRef::Slot;
  const auto &packed = m.textures.at(0), &ao = m.textures.at(1);
  if (packed.slot != Slot::MetallicRoughness || ao.slot != Slot::Occlusion ||
      packed.texCoordMapping != "wear" || packed.channel != ao.channel ||
      packed.sourceNode.lock() != ao.sourceNode.lock())
    return 1;
  const auto &rgb = packed.inlinePixels;
  if (rgb.numComponents != 3 || rgb.data.size() != 12)
    return 1;
  const auto &p = m.physical;
  int worn = 0;
  double headOn = 0, oblique = 0, grazing = 0;
  for (int i = 0; i < 12; i += 3) {
    const double visibility =
        std::lerp(1., ao.inlinePixels.data.at(i) / 255., p.occlusionStrength);
    const double rough = p.roughness * rgb.data.at(i + 1) / 255.;
    const double metal = p.metallic * rgb.data.at(i + 2) / 255.;
    worn += rough > .4 && metal < .1;
    const double f0 = std::lerp(.04, p.baseColor.r, metal);
    auto glint = [&](double cosine) {
      return visibility * std::lerp(f0, 1., std::pow(1 - cosine, 5)) / 4;
    };
    headOn += glint(1);
    oblique += glint(.5);
    grazing += glint(0);
  }
  std::cout << worn
            << " worn patches, indirect red return at 0, 60 and 90 degrees "
            << 100 * headOn << "%, " << 100 * oblique << "%, " << 100 * grazing
            << "%\n";
  return worn == 2 && std::abs(headOn - .36) < 1e-6 &&
                 std::abs(oblique - .3721875) < 1e-6 &&
                 std::abs(grazing - .75) < 1e-6
             ? 0
             : 1;
}
