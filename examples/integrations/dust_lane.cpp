// Budget background stars for a stylized two-layer nebula. Count a
// star as visible if its apparent brightness reaches the display cutoff.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto sky = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<VolumeData DEF="Dust" dimensions="2 1 2">
 <MetadataDouble containerField="metadata" name="starMagnitudes" reference="urn:sky:apparent" value="5 5.7"/>
 <PixelTexture3D containerField="voxels" image="2 2 1 2 0xff55 0xff55 0xff55 0xff55"/>
 <ComposedVolumeStyle>
  <SilhouetteEnhancementVolumeStyle enabled="true" silhouetteRetainedOpacity="0"
      silhouetteBoundaryOpacity="1" silhouetteSharpness="2">
   <PixelTexture3D containerField="surfaceNormals" image="3 2 1 2
      0xff8080 0x8080ff 0xff8080 0x8080ff"/>
  </SilhouetteEnhancementVolumeStyle>
 </ComposedVolumeStyle>
</VolumeData></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto cloud = ex::volumeDescOf(*sky.scene.defs.at("Dust")).value();
  auto record =
      sdk::readField<x3d::core::SFNode>(*cloud.node, "metadata").value();
  auto stars = sdk::readField<x3d::core::MFDouble>(*record, "value").value();
  auto dust = ex::prepareVolume(cloud);
  auto dimming = [&](float x) {
    auto alpha = ex::traceVolume(dust, {x, 0, -1}, {0, 0, 1}).a;
    return -2.5 * std::log10(1. - alpha);
  };
  double lane = dimming(-.5f), clear = dimming(.5f);
  int visible = (stars.at(0) + lane <= 6) + (stars.at(1) + clear <= 6);
  cloud.styles.at(0).styles.at(0).enabled = false;
  double raw = dimming(.5f);
  std::cout << visible << " stars visible, dust lane adds " << lane
            << " mag, unstyled " << raw << " mag\n";
  // The unstyled cloud transmits (2/3)^2, even along face-on normals.
  return !(visible == 2 && std::abs(lane - .872) < .002 && clear < .001 &&
           std::abs(raw - 2.5 * std::log10(2.25)) < 1e-5 &&
           stars.at(1) + raw > 6);
}
