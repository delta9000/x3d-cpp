// Estimate porosity in a synthetic casting coupon by voxel count and
// cross-check the number of metal/air interfaces on every axial ray.
#include "Texture3D.hpp"
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  // One binary CT slice per millimetre, ordered from -Z to +Z.
  constexpr auto scan = R"(<X3D profile="Full" version="4.0">
    <head><unit category="length" name="millimetre" conversionFactor="0.001"/></head>
    <Scene><IsoSurfaceVolumeData dimensions="4 4 8" surfaceValues="0.4">
      <PixelTexture3D containerField="voxels" image="1 4 4 8
        255 255 255 255  255 255 255 255  255 255 255 255  255 255 255 255
        255 255 255 255  255   0 255 255  255 255 255 255  255 255 255 255
        255 255 255 255  255 255 255 255  255 255 255 255  255 255 255 255
        255 255 255 255  255 255 255 255  255 255   0 255  255 255 255 255
        255 255 255 255  255 255 255 255  255 255   0 255  255 255 255 255
        255 255 255 255  255 255 255 255  255 255 255 255  255 255 255 255
        255 255 255 255  255   0 255 255  255 255 255 255  255 255 255 255
        255 255 255 255  255 255 255 255  255 255 255 255  255 255 255 255"/>
      <OpacityMapVolumeStyle/>
    </IsoSurfaceVolumeData></Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(scan, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one coupon");
  const auto &item = session->extractor().item(frame.added.front());
  if (!item.volume ||
      item.volume->kind != extract::VolumeDesc::Kind::IsoSurface)
    throw std::runtime_error("missing casting isosurface");
  const auto &volume = *item.volume;
  const auto ct = extract::prepareVolume(volume);
  const auto *grid = ct.texture(volume.voxels);
  if (!grid || grid->width != 4 || grid->height != 4 || grid->depth != 8)
    throw std::runtime_error("wrong CT resolution");

  // A whole-voxel stride samples the faces of isolated pores, where
  // interpolation gives 0.5. Half steps also visit their zero-valued centres.
  extract::VolumeTraceOptions fine;
  fine.stepScale = .5f;
  const auto size = volume.dimensions;
  int empty = 0, interfaces = 0, missed = 0;
  for (int j = 0; j < 4; ++j) {
    for (int i = 0; i < 4; ++i) {
      const float s = (i + .5f) / 4, t = (j + .5f) / 4;
      int crossings = 0;
      bool air = false;
      for (int k = 0; k < 8; ++k) {
        const auto voxel = extract::sampleVolume(*grid, s, t, (k + .5f) / 8,
                                                 false, false, false, false);
        const bool pore = voxel[0] < .4f;
        crossings += air != pore;
        empty += pore;
        air = pore;
      }
      const x3d::core::SFVec3f start{size.x * (s - .5f), size.y * (t - .5f),
                                     -size.z / 2};
      const auto alpha = extract::traceVolume(ct, start, {0, 0, 1}, fine).a;
      // Each interface transmits 60% under the linear opacity map.
      if (!(std::abs(alpha - (1 - std::pow(.6, crossings))) < 1e-5))
        throw std::runtime_error("trace disagrees with CT transitions");
      interfaces += crossings;
      if (crossings && extract::traceVolume(ct, start, {0, 0, 1}).a == 0)
        ++missed;
    }
  }
  const double fraction = empty / 128.0;
  const double voidMm3 = fraction * size.x * size.y * size.z * 1e9;
  std::cout << "Void volume " << voidMm3 << " mm^3 (" << fraction * 100
            << "%), axial interfaces " << interfaces
            << ", columns missed at full stride " << missed << '\n';
  if (!(std::abs(voidMm3 - 4) < 1e-5) || empty != 4 || interfaces != 6 ||
      missed != 1)
    throw std::runtime_error("expected two short gaps and one double gap");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Casting inspection failed: " << e.what() << '\n';
  return 1;
}
