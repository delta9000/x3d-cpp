// Recover pulse widths from a synthetic magnetic stripe. The RGB normals
// give polarity while forward differences locate each reversal.
#include "Texture3D.hpp"
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;

int main() {
  auto tape = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<VolumeData dimensions="8 1 1">
 <PixelTexture3D containerField="voxels" image="2 8 1 1 255 65535 65535 255 255 255 65535 65535"/>
 <BoundaryEnhancementVolumeStyle enabled="true" retainedOpacity="0" boundaryOpacity="1" opacityFactor="1">
  <MetadataDouble containerField="metadata" name="microsecondsPerCell" reference="urn:stripe:clock" value="2.5"/>
  <PixelTexture3D containerField="surfaceNormals" image="3 8 1 1
  0xff8080 0x8080ff 0x008080 0x8080ff 0x8080ff 0xff8080 0x8080ff 0x8080ff"/>
 </BoundaryEnhancementVolumeStyle>
</VolumeData></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto id = tape->fullSnapshot().added.at(0);
  auto desc = tape->extractor().item(id).volume;
  if (!desc)
    return 1;
  auto scan = ex::prepareVolume(*desc);
  auto &style = desc->styles.at(0);
  auto normals = scan.vectorTexture(style.surfaceNormals);
  if (!normals || !style.node)
    return 2;
  auto clock =
      sdk::readField<x3d::core::SFNode>(*style.node, "metadata").value();
  double tick =
      sdk::readField<x3d::core::MFDouble>(*clock, "value").value().at(0);
  std::vector<double> edges;
  for (int i = 0; i < 8; i++) {
    auto mark = ex::traceVolume(scan, {i - 3.5f, 0, -.5f}, {0, 0, 1});
    if (mark.a > .5f) {
      auto n = ex::sampleVolume(*normals, (i + .5f) / 8, .5f, .5f, false, false,
                                false);
      edges.push_back((n[0] > .5f ? 1 : -1) * (i + 1) * tick);
    }
  }
  // The high run at the end is open. Never close it by wrapping the scan.
  if (edges != std::vector<double>{2.5, -7.5, 15})
    return 3;
  double high = -edges[1] - edges[0], low = edges[2] + edges[1];
  std::cout << "High " << high << " us, low " << low << " us, duty "
            << 100 * high / (high + low) << "%\n";
  return high != 5 || low != 7.5;
}
