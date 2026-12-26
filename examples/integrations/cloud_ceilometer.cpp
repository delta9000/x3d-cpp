// The fourth column is padding for a power-of-two texture.
// Synthetic ceilometer returns. Luminance stores backscatter and alpha
// carries the range bin at 50 m per count for a local peak projection.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace vol = x3d::runtime::extract;

int main() {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
  <X3D profile="Full" version="4.0"><Scene>
    <VolumeData dimensions="200 50 400" visible="true">
      <PixelTexture3D containerField="voxels" description="Backscatter and bin"
        image="2 4 1 8
        0x1001 0x1001 0x1001 0
        0xa002 0x5002 0x4002 0
        0xa003 0x2003 0x3003 0
        0x4004 0xb004 0x7004 0
        0x1005 0x2005 0x2005 0
        0xf006 0xf006 0x1006 0
        0x1007 0xe007 0x1007 0
        0x1008 0x2008 0x1008 0"/>
      <ProjectionVolumeStyle enabled="true" type="MAX" intensityThreshold=".5"/>
    </VolumeData>
  </Scene></X3D>)",
                                                     sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    return 1;
  const auto &scan = session->extractor().item(frame.added.front()).volume;
  if (!scan)
    return 2;
  const auto view = vol::prepareVolume(*scan);
  auto global = *scan;
  global.styles.at(0).intensityThreshold = 0;
  const auto strongest = vol::prepareVolume(global);
  std::array<int, 3> heights{};
  int below = 0;
  for (int i = 0; i < 3; ++i) {
    const x3d::core::SFVec3f start{(i - 1.5f) * 50.f, 0, -200};
    const auto peak = vol::traceVolume(view, start, {0, 0, 1});
    const auto far = vol::traceVolume(strongest, start, {0, 0, 1});
    if (!(std::abs(far.a * 255 - (i == 2 ? 4 : 6)) < .001))
      return 3;
    // No turn above threshold still returns the global peak.
    if (peak.r > .5f)
      heights[i] = 50 * std::lround(peak.a * 255);
    else if (std::abs(peak.r * 255 - 112) < .001)
      ++below;
  }
  std::cout << "Cloud returns " << heights[0] << " m and " << heights[1]
            << " m, " << below << " weak profile(s)\n";
  return heights == std::array{100, 200, 0} && below == 1 ? 0 : 4;
}
