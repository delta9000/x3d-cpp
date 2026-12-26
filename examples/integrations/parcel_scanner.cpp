// Locate a fragile payload by peak return. Inspect only the two 20 mm
// cushion layers in those columns, excluding the bright object between them.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  // The scans share a scalar grid. The second view multiplies opacity
  // by a binary mask of the two outer layers without adding mask colour.
  constexpr auto parcel = R"(<X3D profile="Full" version="4.0"><Scene>
    <VolumeData dimensions=".08 .02 .08">
      <PixelTexture3D DEF="Scan" containerField="voxels" image="1 4 1 4
        85  85  85 85
         0   0   0  0
         0 230 215  0
        85  85   0  0"/>
      <ProjectionVolumeStyle type="MAX"/>
    </VolumeData>
    <VolumeData dimensions=".08 .02 .08">
      <PixelTexture3D USE="Scan" containerField="voxels"/>
      <ComposedVolumeStyle>
        <OpacityMapVolumeStyle/>
        <BlendedVolumeStyle weightFunction1="ALPHA2" weightConstant2="0">
          <PixelTexture3D containerField="voxels" image="1 4 1 4
            255 255 255 255   0 0 0 0   0 0 0 0   255 255 255 255"/>
        </BlendedVolumeStyle>
      </ComposedVolumeStyle>
    </VolumeData>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(parcel, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("expected two views of the parcel");
  extract::PreparedVolume peaks, pads;
  for (auto id : frame.added) {
    const auto &view = session->extractor().item(id).volume;
    if (!view || view->styles.size() != 1)
      throw std::runtime_error("missing scanner style");
    if (view->styles.front().kind == extract::VolumeStyle::Kind::Projection)
      peaks = extract::prepareVolume(*view);
    else if (view->styles.front().kind == extract::VolumeStyle::Kind::Composed)
      pads = extract::prepareVolume(*view);
  }
  if (!peaks.ready() || !pads.ready() ||
      pads.desc->styles.front().styles.size() != 2)
    throw std::runtime_error("incomplete scanner data");

  // A foam layer returns 85/255, transmitting two thirds per layer.
  // Columns 3 and 4 both lack rear foam, but only 3 contains glass.
  constexpr std::array reference{85, 230, 215, 85};
  int occupied = 0, gaps = 0;
  for (int i = 0; i < 4; ++i) {
    const float x = .02f * (i - 1.5f);
    const x3d::core::SFVec3f front{x, 0, -.04f};
    const auto peak = extract::traceVolume(peaks, front, {0, 0, 1}).r * 255;
    const auto covered = extract::traceVolume(pads, front, {0, 0, 1}).a;
    const double expected = i < 2 ? 1 - 4. / 9 : 1. / 3;
    if (!(std::abs(peak - reference[i]) < .001 &&
          std::abs(covered - expected) < 1e-5))
      throw std::runtime_error("projection or foam calibration failed");
    if (peak < 200)
      continue;
    ++occupied;
    if (covered < .5f) {
      const auto rear =
          extract::traceVolume(pads, {x, 0, .04f}, {0, 0, -1}, {}, .02f);
      if (i != 2 || !(rear.a < 1e-5f))
        throw std::runtime_error("incorrect gap location");
      ++gaps;
      std::cout << "Missing rear cushion at x = " << x * 1000 << " mm, peak "
                << peak << '\n';
    }
  }

  // Without the opacity map a single-channel zero still has alpha one.
  auto raw = *pads.desc;
  auto &chain = raw.styles.front().styles;
  chain.erase(chain.begin());
  const auto blank = extract::traceVolume(
      extract::prepareVolume(raw), {.01f, 0, .04f}, {0, 0, -1}, {}, .02f);
  std::cout << occupied << " payload columns, " << gaps
            << " uncovered, raw gap alpha " << blank.a << '\n';
  if (occupied != 2 || gaps != 1 || !(blank.a > .999f))
    throw std::runtime_error("incorrect packing assessment");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Parcel scan failed: " << e.what() << '\n';
  return 1;
}
