// A reversible bead curtain shows a different colour to each queue.
// Back-facing beads must let the next layer show through.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<VolumeData DEF="Curtain" dimensions="1 1 2">
 <PixelTexture3D containerField="voxels" image="1 1 1 2 255 255"/>
 <CartoonVolumeStyle enabled="true" colorSteps="2" orthogonalColor="0 1 0 1" parallelColor="1 0 0 1">
  <MetadataInteger containerField="metadata" name="beadsPerPanel" reference="urn:queue:assembly" value="120"/>
  <PixelTexture3D containerField="surfaceNormals" image="3 1 1 2 0x8080ff 0xff807f"/>
 </CartoonVolumeStyle>
</VolumeData></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto curtain = ex::volumeDescOf(*doc.scene.defs.at("Curtain")).value();
  auto &paint = curtain.styles.at(0);
  auto data =
      sdk::readField<x3d::core::SFNode>(*paint.node, "metadata").value();
  int beads = sdk::readField<x3d::core::MFInt32>(*data, "value").value().at(0);
  auto view = ex::prepareVolume(curtain);
  auto front = ex::traceVolume(view, {0, 0, 1}, {0, 0, -1});
  auto rear = ex::traceVolume(view, {0, 0, -1}, {0, 0, 1});
  auto partial = ex::traceVolume(view, {0, 0, 1}, {0, 0, -1}, {}, 1);
  if (front.a != 1 || rear.a != 1 || partial.a != 0)
    return 1;
  int green = beads * int(front.g + rear.g),
      red = beads * int(front.r + rear.r);
  std::cout << "Queue curtain needs " << green << " green beads and " << red
            << " red beads\n";
  paint.enabled = false;
  auto hidden = ex::traceVolume(view, {0, 0, 1}, {0, 0, -1});
  return !(green == 120 && red == 120 && front.g == 1 && rear.r == 1 &&
           hidden.a == 0);
}
