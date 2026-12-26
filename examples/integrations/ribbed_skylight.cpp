// Locate two ray footprints at the underside of a ribbed glass sample.
// The host traces Snell refraction in cross section. Preview transparency
// controls compositing independently of the measured refractive index.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto roof = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><PhysicalMaterial DEF="Glass" transparency=".875" metallic="0"
     normalTextureMapping="groove" normalScale=".75">
   <MetadataDouble containerField="metadata" name="index" reference="urn:glass:optics" value="1.5"/>
   <PixelTexture containerField="normalTexture" image="2 1 3 0xFF80FF 0x0080FF"/>
 </PhysicalMaterial></Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">
   <Coordinate point="0 0 0 .2 0 0 .2 .3 0 0 .3 0"/>
   <TextureCoordinate mapping="groove" point="0 0 1 0 1 1 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto glass = roof->scene().defs.at("Glass");
  auto info = sdk::readField<x3d::core::SFNode>(*glass, "metadata").value();
  double index =
      sdk::readField<x3d::core::MFDouble>(*info, "value").value().at(0);
  auto id = roof->fullSnapshot().added.at(0);
  auto surface = [&]() -> const sdk::MaterialDesc & {
    return roof->extractor().item(id).material;
  };
  auto shift = [&](int rib) {
    const auto &m = surface();
    const auto &map = m.textures.at(0);
    if (map.slot != sdk::TextureRef::Slot::Normal ||
        map.texCoordMapping != "groove")
      return -1.;
    const auto &rgb = map.inlinePixels.data;
    double a = std::atan2(m.normalScale * (2 * rgb.at(3 * rib) - 255),
                          2 * rgb.at(3 * rib + 2) - 255);
    return 50 * std::tan(a - std::asin(std::sin(a) / index));
  };
  double right = shift(0), left = shift(1);
  if (!surface().blended() || surface().toRGBA().a != .125f)
    return 1;
  if (roof->context().writeField(glass.get(), "transparency", 0.f) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  roof->tick(1);
  roof->delta();
  std::cout << "Ray offsets at 50 mm depth " << left << " and " << right
            << " mm\n";
  return !(std::abs(right - 11.81187) < .001 && std::abs(left + right) < .001 &&
           !surface().blended() && shift(0) == right);
}
