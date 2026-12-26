// Recover synthetic ice thickness and bed elevation on two survey lines.
// The scanner encodes a fixed opacity per 25 m of each material.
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
  // Each plane starts at the valley floor. IDs 0, 1 and 2 mark air,
  // glacier ice and bedrock. The authored view isolates ice.
  constexpr auto survey = R"(<X3D profile="Full" version="4.0"><Scene>
    <SegmentedVolumeData dimensions="100 100 50" segmentEnabled="false true false">
      <PixelTexture3D containerField="voxels" image="1 4 4 2
        204 204 204 204   204  51  51 204    0 51 51 51   0  0 51 0
        204 204 204 204   204 204  51 204   51 51 51 204  0 51  0 0"/>
      <PixelTexture3D containerField="segmentIdentifiers" image="1 4 4 2
        2 2 2 2   2 1 1 2   0 1 1 1   0 0 1 0
        2 2 2 2   2 2 1 2   1 1 1 2   0 1 0 0"/>
    </SegmentedVolumeData>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(survey, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one valley section");
  const auto &item = session->extractor().item(frame.added.front());
  if (!item.volume || item.volume->kind != extract::VolumeDesc::Kind::Segmented)
    throw std::runtime_error("missing material labels");
  const auto &section = *item.volume;
  const auto ice = extract::prepareVolume(section);
  const auto *ids = ice.texture(section.segmentIdentifiers);
  if (!ice.ready() || !ids || ids->width != 4 || ids->height != 4 ||
      ids->depth != 2)
    throw std::runtime_error("missing survey grid");
  auto bed = section;
  bed.segmentEnabled = {false, false, true};
  const auto rock = extract::prepareVolume(bed);

  // With N occupied cells the transmitted fraction is T_cell raised to N.
  const auto thickness = [](float opacity, double transmission) {
    return 25 * std::log1p(-double(opacity)) / std::log(transmission);
  };
  // Independent sounding log in metres above the section base.
  constexpr std::array sounding{50, 25, 25, 50, 50, 50, 25, 75};
  constexpr std::array cores{0, 50, 75, 25, 25, 50, 50, 0};
  double iceVolume = 0;
  for (int n = 0; n < 8; ++n) {
    const x3d::core::SFVec3f top{25.f * (n % 4 - 1.5f), 50,
                                 25.f * (n / 4 - .5f)};
    const auto iceAlpha = extract::traceVolume(ice, top, {0, -1, 0}).a;
    const auto rockAlpha = extract::traceVolume(rock, top, {0, -1, 0}).a;
    const double depth = thickness(iceAlpha, .8);
    const double elevation = thickness(rockAlpha, .2);
    if (!(std::abs(depth - cores[n]) < .001 &&
          std::abs(elevation - sounding[n]) < .001))
      throw std::runtime_error("inconsistent ice or bedrock profile");
    iceVolume += depth * 25 * 25;
    std::cout << "Station " << n + 1 << ", bed " << elevation << " m, ice "
              << depth << " m\n";
  }

  // An omitted flag defaults to enabled. On bare rock this gives a signal
  // through two rock cells even when the first two flags match the ice view.
  auto partial = section;
  partial.segmentEnabled.resize(2);
  const auto leak = extract::traceVolume(extract::prepareVolume(partial),
                                         {-37.5f, 50, -12.5f}, {0, -1, 0})
                        .a;
  std::cout << "Ice volume " << iceVolume
            << " m^3, exposed rock opacity with short mask " << leak << '\n';
  if (!(std::abs(iceVolume - 171875) < .1 && std::abs(leak - .96) < 1e-5))
    throw std::runtime_error("incorrect volume or segment mask");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Glacier survey failed: " << e.what() << '\n';
  return 1;
}
