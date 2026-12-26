// Survey the steep faces on a dune map. A flat-colour locator in the
// field guide also carries the survey normals needed by the analysis tool.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  auto guide = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><UnlitMaterial DEF="Sand" emissiveColor="1 .8 .5"
   normalTextureMapping="survey" normalScale=".5">
   <MetadataFloat containerField="metadata" name="steepDegrees" reference="urn:dunes:legend" value="25"/>
   <PixelTexture containerField="normalTexture" image="2 2 3 0xFF80FF 0x0080FF 0x80FFFF 0x8080FF"/>
 </UnlitMaterial></Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">
   <Coordinate point="0 0 0 20 0 0 20 20 0 0 20 0"/>
   <TextureCoordinate mapping="survey" point="0 0 1 0 1 1 0 1"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto sand = guide->scene().defs.at("Sand");
  auto legend = sdk::readField<x3d::core::SFNode>(*sand, "metadata").value();
  double threshold =
      sdk::readField<x3d::core::MFFloat>(*legend, "value").value().at(0);
  auto frame = guide->fullSnapshot();
  const auto &feed = guide->extractor();
  const auto &m = feed.item(frame.added.at(0)).material;
  const auto &ref = m.textures.at(0);
  if (ref.slot != sdk::TextureRef::Slot::Normal ||
      ref.texCoordMapping != "survey")
    return 1;
  const auto &im = ref.inlinePixels;
  int steep = 0, north = 0;
  for (std::size_t i = 0; i < im.data.size(); i += 3) {
    double x = 2 * im.data.at(i) - 255, y = 2 * im.data.at(i + 1) - 255,
           z = 2 * im.data.at(i + 2) - 255;
    double angle = std::atan2(m.normalScale * std::hypot(x, y), z) * 180 /
                   std::numbers::pi;
    if (angle > threshold) {
      ++steep;
      north += y > std::abs(x);
    }
  }
  auto size = feed.sceneWorldBounds().size();
  double area = size.x * size.y / (im.width * im.height);
  sdk::GltfWriteReport report;
  auto glb = sdk::writeGlb(feed, frame.added, {}, &report);
  std::cout << "Steep " << steep * area << " m^2, north " << north * area
            << " m^2, unmapped slots " << report.unmappedTextureSlots << "\n";
  return !(steep * area == 300 && north * area == 100 && !glb.empty() &&
           report.unmappedTextureSlots == 1);
}
