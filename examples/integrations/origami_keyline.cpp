// Estimate black ink on a white origami diagram. A fold gets a keyline
// only when its normal lies outside the 30 degree cone around either pole.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/nodes/EdgeEnhancementVolumeStyle.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<VolumeData DEF="Paper" dimensions="4 1 1">
 <PixelTexture3D containerField="voxels" image="1 4 1 1 255 255 255 255"/>
 <ComposedVolumeStyle>
  <EdgeEnhancementVolumeStyle DEF="Ink" enabled="false" gradientThreshold=".523599" edgeColor="0 0 0 1">
   <MetadataFloat containerField="metadata" name="pixelAreaMM2" reference="urn:fold:proof" value="6"/>
   <PixelTexture3D containerField="surfaceNormals" image="3 4 1 1 0x8080ff 0xda80da 0xff8080 0x808000"/>
  </EdgeEnhancementVolumeStyle>
 </ComposedVolumeStyle>
</VolumeData></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &ink = dynamic_cast<x3d::nodes::EdgeEnhancementVolumeStyle &>(
      *doc.scene.defs.at("Ink"));
  float area = sdk::readField<x3d::core::MFFloat>(*ink.getMetadata(), "value")
                   .value()
                   .at(0);
  auto coverage = [&]() {
    auto sheet = ex::volumeDescOf(*doc.scene.defs.at("Paper")).value();
    auto proof = ex::prepareVolume(sheet);
    double total = 0;
    for (int i = 0; i < 4; ++i) {
      auto c = ex::traceVolume(proof, {i - 1.5f, 0, .5f}, {0, 0, -1});
      if (c.a != 1 || (i == 3 && c.r != 1))
        return -1.;
      total += area * (1 - c.r);
    }
    return total;
  };
  if (coverage() != 0)
    return 1;
  ink.setEnabled(true);
  double black = coverage();
  // 45 and 90 degree folds use fractional and full ink, to RGB8 precision.
  std::cout << "Fold keylines cover " << black << " mm^2\n";
  return !(std::abs(black - 6 * (2 - std::sqrt(.5))) < .03);
}
