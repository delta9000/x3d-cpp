// Count visible cork bales on a return pallet. The displayed bounding
// box includes an empty handling bay on the positive X side.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/nodes/SegmentedVolumeData.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<SegmentedVolumeData DEF="Load" dimensions="2 1 1" segmentEnabled="false true false"
 bboxDisplay="true" bboxCenter=".25 0 0" bboxSize="2.5 1 1">
 <MetadataInteger containerField="metadata" name="kgPerBale" reference="urn:cork:dispatch" value="12"/>
 <PixelTexture3D containerField="voxels" image="1 4 2 2 255 255 255 255 255 255 255 255 255 255 255 255 255 255 255 255"/>
 <PixelTexture3D containerField="segmentIdentifiers" image="1 4 2 2 1 0 2 1 0 0 1 0  1 0 2 0 1 2 0 1"/>
</SegmentedVolumeData></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &load = dynamic_cast<x3d::nodes::SegmentedVolumeData &>(
      *doc.scene.defs.at("Load"));
  int kg = sdk::readField<x3d::core::MFInt32>(*load.getMetadata(), "value")
               .value()
               .at(0);
  auto desc = ex::volumeDescOf(load).value();
  auto stock = ex::prepareVolume(desc);
  auto *ids = stock.texture(desc.segmentIdentifiers);
  if (!ids || !load.getBboxDisplay())
    return 1;
  int bales = 0, columns = 0;
  float pitch = desc.dimensions.x / ids->width;
  float right = load.getBboxCenter().x + load.getBboxSize().x / 2;
  for (float x = right - pitch / 2; x > right - load.getBboxSize().x;
       x -= pitch) {
    for (float y : {-.25f, .25f}) {
      auto hit = ex::traceVolume(stock, {x, y, -.5f}, {0, 0, 1});
      if (x > 1 && hit.a != 0)
        return 2;
      columns += hit.a > 0;
      for (float z : {-.25f, .25f}) {
        auto p = ex::volumeTexCoord(desc, {x, y, z});
        if (p.x > 1)
          continue;
        auto label =
            ex::sampleVolume(*ids, p.x, p.y, p.z, false, false, false, false);
        bales += desc.segmentOn(int(label[0] * 255 + .5f));
      }
    }
  }
  std::cout << columns << " occupied columns, " << bales * kg << " kg cork, "
            << right - desc.dimensions.x / 2 << " m handling gap\n";
  return !(columns == 5 && bales * kg == 72 && right == 1.5f);
}
