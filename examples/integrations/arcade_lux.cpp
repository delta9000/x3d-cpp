// Find the first 100 lux contour from the marked entrance of a covered
// shopping arcade. The light survey starts one metre inside that frame.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/nodes/IsoSurfaceVolumeData.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<IsoSurfaceVolumeData DEF="Arcade" dimensions="4 1 1" surfaceValues=".25"
   bboxDisplay="true" bboxCenter="1 0 0" bboxSize="8 1 1">
 <MetadataFloat containerField="metadata" name="fullScaleLux" reference="urn:arcade:meter" value="400"/>
 <PixelTexture3D containerField="voxels" image="1 4 1 1 0 85 170 255"/>
</IsoSurfaceVolumeData></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &node = dynamic_cast<x3d::nodes::IsoSurfaceVolumeData &>(
      *doc.scene.defs.at("Arcade"));
  if (!node.getBboxDisplay())
    return 1;
  float full = sdk::readField<x3d::core::MFFloat>(*node.getMetadata(), "value")
                   .value()
                   .at(0);
  auto map = ex::volumeDescOf(node).value();
  auto field = ex::prepareVolume(map);
  float end = node.getBboxSize().x;
  float gate = node.getBboxCenter().x - end / 2;
  auto probe = [&](float length) {
    return ex::traceVolume(field, {gate, 0, 0}, {1, 0, 0}, {}, length);
  };
  if (probe(1).a != 0 || probe(end).a != 1)
    return 2;
  float start = 0;
  for (int i = 0; i < 20; i++) {
    float mid = (start + end) / 2;
    if (probe(mid).a > 0)
      end = mid;
    else
      start = mid;
  }
  double lux = probe(end).r * full;
  std::cout << "First " << lux << " lux at " << end << " m from entrance\n";
  // The crossing is 3/4 of the way from the first to second voxel centre.
  return !(std::abs(end - 2.25) < 1e-4 && std::abs(lux - 100) < .01);
}
