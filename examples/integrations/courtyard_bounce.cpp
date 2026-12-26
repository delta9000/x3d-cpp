// Estimate diffuse luminance on a grey courtyard wall in overcast light.
// The two maps encode linear grey reflectance and red-channel sky visibility.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
int main() {
  auto court = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><Material DEF="Wall" ambientIntensity=".5" occlusionStrength=".75"
   ambientTextureMapping="bays" occlusionTextureMapping="bays">
   <MetadataFloat containerField="metadata" name="skyLux" reference="urn:court:meter" value="800"/>
   <PixelTexture containerField="ambientTexture" image="2 1 3 0xFFFFFF 0x999999"/>
   <PixelTexture containerField="occlusionTexture" image="2 1 3 0x00FFFF 0xFF0000"/>
 </Material></Appearance>
 <IndexedFaceSet coordIndex="0 1 2 3 -1"><Coordinate point="0 0 0 4 0 0 4 2 0 0 2 0"/>
   <TextureCoordinate mapping="bays" point="0 0 1 0 1 1 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto wall = court->scene().defs.at("Wall");
  auto meter = sdk::readField<x3d::core::SFNode>(*wall, "metadata").value();
  double lux =
      sdk::readField<x3d::core::MFFloat>(*meter, "value").value().at(0);
  auto id = court->fullSnapshot().added.at(0);
  auto luminance = [&](int bay) {
    const auto &m = court->extractor().item(id).material;
    double reflectance = -1, visible = -1;
    for (const auto &map : m.textures) {
      if (map.texCoordMapping != "bays")
        return -1.;
      double red = map.inlinePixels.data.at(3 * bay) / 255.;
      if (map.slot == sdk::TextureRef::Slot::Ambient)
        reflectance = red;
      if (map.slot == sdk::TextureRef::Slot::Occlusion)
        visible = red;
    }
    if (visible < 0 || reflectance < 0)
      return -1.;
    return lux * m.phong.ambientIntensity * reflectance *
           std::lerp(1., visible, m.phong.occlusionStrength) / std::numbers::pi;
  };
  auto recess = luminance(0), open = luminance(1);
  if (court->context().writeField(wall.get(), "occlusionStrength", 0.f) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  court->tick(1);
  auto change = court->delta();
  auto bare = luminance(0);
  std::cout << "Recess " << recess << ", open " << open << ", no occlusion "
            << bare << " cd/m^2\n";
  return !(change.updatedMaterial.size() == 1 &&
           std::abs(recess - 31.831) < .001 && std::abs(open - 76.394) < .001 &&
           std::abs(bare - 127.324) < .001);
}
