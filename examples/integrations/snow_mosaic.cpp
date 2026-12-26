// Mock satellite tiles use binary visible, shortwave infrared and
// cloud flags. A 3D transfer cube maps them to a snow coverage mask.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace vol = x3d::runtime::extract;

int main() {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
  <X3D profile="Full" version="4.0"><Scene>
    <VolumeData dimensions="120 60 30" bboxCenter="0 0 0" bboxSize="120 60 30" bboxDisplay="false">
      <PixelTexture3D containerField="voxels" image="3 4 2 1
               0xff0000 0xffff00 0xff00ff 0xff0000
               0x000000 0xff0000 0xffffff 0x00ff00"/>
      <OpacityMapVolumeStyle enabled="true">
        <PixelTexture3D containerField="transferFunction" description="Clear tiles then cloudy tiles"
             image="2 2 2 2 0x00ff 0xffff 0x00ff 0x00ff 0 0 0 0"/>
      </OpacityMapVolumeStyle>
    </VolumeData>
  </Scene></X3D>)",
                                                     sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    return 1;
  const auto &desc = session->extractor().item(frame.added.front()).volume;
  if (!desc)
    return 2;
  const auto tiles = vol::prepareVolume(*desc);
  const auto *grid = tiles.texture(desc->voxels);
  if (!grid || grid->width != 4 || grid->height != 2)
    return 3;
  const float dx = desc->dimensions.x / grid->width,
              dy = desc->dimensions.y / grid->height;
  auto sample = [&](float x, float y) {
    return vol::traceVolume(tiles, {x, y, -15}, {0, 0, 1});
  };
  double clear = 0, snow = 0;
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 4; ++x) {
      const auto tile = sample((x - 1.5f) * dx, (y - .5f) * dy);
      clear += tile.a * dx * dy;
      snow += tile.r * tile.a * dx * dy;
    }
  // On the boundary of clear snow and cloud, interpolation precedes
  // classification. Mixed flags would bias a categorical area report.
  const auto edge = sample(30, -15);
  std::cout << "Snow " << snow << " m^2 of " << clear
            << " m^2 clear, edge opacity " << edge.a << '\n';
  return snow == 2700 && clear == 5400 && std::abs(edge.a - .5f) < 1e-5 &&
                 std::abs(edge.r - .5f) < 1e-5
             ? 0
             : 4;
}
