// Estimate the width of a detached patch under a fresco. A depth gate
// at the first bond line separates lifting plaster from the gap's sidewall.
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
  // A millimetre per sample. Two empty slices under columns 2 through 4
  // separate the pigment carrier at -Z from the backing at +Z.
  constexpr auto fresco = R"(<X3D profile="Full" version="4.0">
    <head><unit category="length" name="millimetre" conversionFactor="0.001"/></head>
    <Scene><VolumeData dimensions="8 1 4">
      <PixelTexture3D containerField="voxels" image="1 8 1 4
        255 255 255 255 255 255 255 255
        255 255   0   0   0 255 255 255
        255 255   0   0   0 255 255 255
        255 255 255 255 255 255 255 255"/>
      <ComposedVolumeStyle>
        <OpacityMapVolumeStyle/>
        <BoundaryEnhancementVolumeStyle retainedOpacity="0"
          boundaryOpacity="0.5" opacityFactor="1"/>
        <EdgeEnhancementVolumeStyle edgeColor="1 0 0 1" gradientThreshold="0.6"/>
      </ComposedVolumeStyle>
    </VolumeData></Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(fresco, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one plaster section");
  const auto &view = session->extractor().item(frame.added.front()).volume;
  if (!view)
    throw std::runtime_error("missing fresco volume");
  const auto scan = extract::prepareVolume(*view);
  const auto *grid = scan.texture(view->voxels);
  if (!grid || grid->width != 8 || grid->depth != 4 || grid->height != 1)
    throw std::runtime_error("incorrect plaster sampling");
  const float pitch = view->dimensions.x / grid->width;
  int visible = 0, detached = 0, edges = 0;
  for (unsigned i = 0; i < grid->width; ++i) {
    const x3d::core::SFVec3f p{(i - 3.5f) * pitch, 0, -view->dimensions.z / 2};
    const auto all = extract::traceVolume(scan, p, {0, 0, 1});
    const auto bond = extract::traceVolume(scan, p, {0, 0, 1}, {}, pitch);

    // Forward differences see the gap from the solid column to its left.
    // Two red sidewall samples each pass half the light. A face-on gap
    // contributes just one white sample at the underside of the carrier.
    const bool lifted = i >= 2 && i <= 4;
    const double expected = lifted ? .5 : 0;
    const bool red = all.r > .99f && all.g < .01f && all.b < .01f;
    if (!(std::abs(bond.a - expected) < 1e-5 &&
          std::abs(all.a - (i == 1 ? .75 : expected)) < 1e-5) ||
        red != (i == 1) || (lifted && !(bond.g > .99f && bond.b > .99f)))
      throw std::runtime_error("incorrect bond line or sidewall");
    visible += all.a > .25f;
    detached += bond.a > .25f;
    edges += red;
  }
  const float mm = pitch * 1000;
  std::cout << "Full projection " << visible * mm << " mm, red edge columns "
            << edges << ", detached width " << detached * mm << " mm\n";
  if (edges != 1 || visible != 4 || !(std::abs(detached * mm - 3) < 1e-5))
    throw std::runtime_error("delamination width disagrees with the section");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Fresco inspection failed: " << e.what() << '\n';
  return 1;
}
