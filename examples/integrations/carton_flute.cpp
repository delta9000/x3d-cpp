// Estimate paper consumption from an idealized repeating corrugation.
// Each texel covers a fixed horizontal pitch. Integrate the signed slope
// along the machine direction and reject an open seam before tiling.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <optional>
namespace sdk = x3d::sdk;
int main() {
  auto mill = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><Material normalScale=".75" normalTextureMapping="ridges">
   <PixelTexture DEF="Flutes" containerField="normalTexture" image="4 1 3 0x0080FF 0x0080FF 0xFF80FF 0xFF80FF">
    <MetadataDouble containerField="metadata" name="pitchMM" reference="urn:carton:raster" value="2"/>
   </PixelTexture>
 </Material></Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">
  <Coordinate point="0 0 0 .008 0 0 .008 .1 0 0 .1 0"/>
  <TextureCoordinate mapping="ridges" point="0 0 1 0 1 1 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto raster = mill->scene().defs.at("Flutes");
  auto spec = sdk::readField<x3d::core::SFNode>(*raster, "metadata").value();
  double pitch =
      sdk::readField<x3d::core::MFDouble>(*spec, "value").value().at(0);
  auto id = mill->fullSnapshot().added.at(0);
  auto feed = [&]() -> std::optional<double> {
    const auto &m = mill->extractor().item(id).material;
    const auto &map = m.textures.at(0);
    if (map.slot != sdk::TextureRef::Slot::Normal ||
        map.texCoordMapping != "ridges")
      return {};
    auto &rgb = map.inlinePixels.data;
    double z = 0, length = 0;
    for (std::size_t i = 0; i < rgb.size(); i += 3) {
      double nz = 2 * rgb.at(i + 2) - 255;
      if (nz <= 0)
        return {};
      double rise = -pitch * m.normalScale * (2 * rgb.at(i) - 255) / nz;
      length += std::hypot(pitch, rise);
      z += rise;
    }
    if (std::abs(z) > .001)
      return {};
    return length;
  };
  auto stock = feed();
  auto bent = sdk::readField<x3d::core::SFImage>(*raster, "image").value();
  bent.data.at(0) = 255;
  if (mill->context().writeField(raster.get(), "image", bent) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  mill->tick(1);
  mill->delta();
  auto damaged = feed();
  std::cout << "Paper " << stock.value_or(0) << " mm per repeat, seam rejected "
            << !damaged << "\n";
  return !(stock && std::abs(*stock - 10) < .001 && !damaged);
}
