// Meter the red circuits of an office tower's night display. Each texel
// represents one bay. The controller uses sRGB codes for linear lamp duty.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto tower = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><Material emissiveColor="1 0 0" emissiveTextureMapping="floors">
   <PixelTexture DEF="Schedule" containerField="emissiveTexture" image="2 2 4 0xFF000000 0x000000FF 0x800000FF 0x00000000">
     <MetadataDouble containerField="metadata" name="bayWatts" reference="urn:facade:driver" value="50"/>
   </PixelTexture>
 </Material></Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">
   <Coordinate point="0 0 0 6 0 0 6 6 0 0 6 0"/>
   <TextureCoordinate mapping="floors" point="0 0 1 0 1 1 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto schedule = tower->scene().defs.at("Schedule");
  auto driver =
      sdk::readField<x3d::core::SFNode>(*schedule, "metadata").value();
  auto rated =
      sdk::readField<x3d::core::MFDouble>(*driver, "value").value().at(0);
  auto id = tower->fullSnapshot().added.at(0);
  auto watts = [&] {
    const auto &m = tower->extractor().item(id).material;
    const auto &map = m.textures.at(0);
    if (m.blended() || map.slot != sdk::TextureRef::Slot::Emissive ||
        map.texCoordMapping != "floors")
      return -1.;
    double total = 0;
    const auto &im = map.inlinePixels;
    for (std::size_t i = 0; i < im.data.size(); i += im.numComponents) {
      double code = im.data.at(i) / 255.;
      total += rated * m.emissive.r *
               (code <= .04045 ? code / 12.92
                               : std::pow((code + .055) / 1.055, 2.4));
    }
    return total;
  };
  double evening = watts();
  auto late = sdk::readField<x3d::core::SFImage>(*schedule, "image").value();
  late.data.at(0) = 0;
  if (tower->context().writeField(schedule.get(), "image", late) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  tower->tick(1);
  auto update = tower->delta();
  double night = watts();
  std::cout << "Evening " << evening << " W, night " << night << " W\n";
  return !(update.updatedMaterial.size() == 1 &&
           std::abs(evening - 60.793) < .001 &&
           std::abs(night - 10.793) < .001);
}
