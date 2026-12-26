// Compare the mean moisture of synthetic core veneers across three
// plywood strips. Pad the fourth strip and last three slices with segment zero.
// Ignore the freshly sealed skins when sizing a drying run.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace vol = x3d::runtime::extract;

int main() {
  auto job = R"(<X3D profile="Full" version="4.0"><Scene>
   <SegmentedVolumeData dimensions=".008 .002 .016" segmentEnabled="false true" visible="true">
     <PixelTexture3D containerField="voxels" description="Moisture tenths of a percent"
        image="1 4 1 8 20 20 20 0  70 90 150 0  80 130 145 0  90 140 155 0  20 20 20 0
               0 0 0 0  0 0 0 0  0 0 0 0"/>
     <PixelTexture3D containerField="segmentIdentifiers"
        image="1 4 1 8 0 0 0 0  1 1 1 0  1 1 1 0  1 1 1 0  0 0 0 0
               0 0 0 0  0 0 0 0  0 0 0 0"/>
     <OpacityMapVolumeStyle containerField="renderStyle" enabled="false"/>
     <ProjectionVolumeStyle containerField="renderStyle" type="AVERAGE"/>
   </SegmentedVolumeData>
 </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(job, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    return 1;
  const auto &panel = session->extractor().item(snapshot.added.front()).volume;
  if (!panel)
    return 2;
  auto core = vol::prepareVolume(*panel);
  const auto *labels = core.texture(panel->segmentIdentifiers);
  if (!labels || labels->depth != 8)
    return 3;

  constexpr std::array expected{8., 12., 15.};
  const float pitch = panel->dimensions.x / 4;
  float wetWidth = 0;
  for (int strip = 0; strip < 3; ++strip) {
    const auto mean =
        vol::traceVolume(core, {(strip - 1.5f) * pitch, 0, -.008f}, {0, 0, 1});
    const double percent = 25.5 * mean.r;
    if (!(mean.a == 1 && std::abs(percent - expected[strip]) < .001))
      return 4;
    if (percent > 13)
      wetWidth += pitch;
    std::cout << "Strip " << strip + 1 << " core " << percent << "%\n";
  }
  // Simulate an older four-slice label map. It cannot label any
  // samples in this scan and the default segment zero is hidden.
  auto &old = core.textures.at(panel->segmentIdentifiers).value();
  old.depth = 4;
  old.rgba.resize(4 * old.width * old.height * old.depth);
  const auto stale =
      vol::traceVolume(core, {.5f * pitch, 0, -.008f}, {0, 0, 1});
  std::cout << "Width over 13% " << 1000 * wetWidth << " mm, stale map alpha "
            << stale.a << '\n';
  return std::abs(wetWidth - .002) < 1e-6 && stale.a == 0 ? 0 : 5;
}
