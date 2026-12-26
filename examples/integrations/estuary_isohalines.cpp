// Map sharp salinity fronts across two estuary transects. Salinity
// spans 0 to 32 g/kg. Independent gradient samples flag diffuse fronts.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;
namespace vol = x3d::runtime::extract;

int main() {
  const auto scene = R"(<X3D profile="Full" version="4.0"><Scene>
  <IsoSurfaceVolumeData dimensions="200 100 200" surfaceValues=".375"
      contourStepSize=".25" surfaceTolerance=".1" visible="true">
    <PixelTexture3D containerField="voxels" image="1 2 1 2 0 0 255 255"/>
    <PixelTexture3D containerField="gradients"
       image="3 2 1 2 0x8080ff 0x808081 0x8080ff 0x808081"/>
    <OpacityMapVolumeStyle enabled="true"/>
  </IsoSurfaceVolumeData></Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scene, sdk::Encoding::XML));
  const auto snap = session->fullSnapshot();
  if (snap.truncated || snap.added.size() != 1)
    return 1;
  const auto &map = session->extractor().item(snap.added.front()).volume;
  if (!map)
    return 2;
  const auto scan = vol::prepareVolume(*map);
  if (!scan.vectorTexture(map->gradients))
    return 3;
  const auto fronts = map->isoValues();
  if (fronts != std::vector<float>{.125, .375, .625, .875})
    return 4;
  // Half-cell steps visit both sample centres. The four crossings
  // transmit 7/8, 5/8, 3/8 and 1/8 independently.
  vol::VolumeTraceOptions opt;
  opt.stepScale = .5f;
  const auto transect = [&](float x) {
    return vol::traceVolume(scan, {x, 0, -100}, {0, 0, 1}, opt).a;
  };
  const auto sharp = transect(-50), diffuse = transect(50);
  // Explicitly listing a second front cancels the whole contour series.
  auto selected = *map;
  selected.surfaceValues.push_back(.625f);
  const auto pair = vol::traceVolume(vol::prepareVolume(selected),
                                     {-50, 0, -100}, {0, 0, 1}, opt);
  std::cout << fronts.size() << " fronts, " << 32 * fronts.front() << " to "
            << 32 * fronts.back() << " g/kg, opacity " << sharp << " vs "
            << diffuse << ", middle pair " << pair.a << '\n';
  return std::abs(sharp - (1 - 105. / 4096)) < 1e-5 && diffuse == 0 &&
                 std::abs(pair.a - 49. / 64) < 1e-5
             ? 0
             : 5;
}
