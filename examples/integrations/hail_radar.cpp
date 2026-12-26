// Flag possible hail where two synthetic elevation scans both reach 55 dBZ.
// The sweeps share a ground range grid. Reflectivity alone cannot confirm hail.
#include "Texture3D.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  // Each slice has two one-degree rays and four 500 m gates from 10 km.
  // The high byte stores integer dBZ and the low byte marks valid samples.
  constexpr auto scans = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance><ComposedTexture3D>
      <PixelTexture image="4 2 2
          0x00ff 0x3cff 0x0000 0x37ff
          0x22ff 0x36ff 0x3bff 0x2fff"/>
      <PixelTexture image="4 2 2
          0x00ff 0x38ff 0x3eff 0x30ff
          0x22ff 0x37ff 0x37ff 0x28ff"/>
    </ComposedTexture3D></Appearance><Box/></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scans, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing radar scans");
  const auto &item = session->extractor().item(frame.added.front());
  const auto grid = extract::volumeOf(item.material.textures.at(0));
  if (!grid || grid->width != 4 || grid->height != 2 || grid->depth != 2 ||
      grid->components != 2)
    throw std::runtime_error("unexpected radar grid");

  const auto gate = [&](float km, int ray, int tilt) -> std::optional<int> {
    const auto sample =
        extract::sampleVolume(*grid, (km - 10) / 2, (ray + .5f) / 2,
                              (tilt + .5f) / 2, false, false, false, false);
    if (sample[3] == 0)
      return std::nullopt;
    return static_cast<int>(std::lround(sample[0] * 255));
  };

  // A quarter of the way from a strong return to a missing gate, the
  // default filter blends both the reflectivity and the validity mask.
  const auto blend =
      extract::sampleVolume(*grid, .4375f, .25f, .25f, false, false, false);
  std::cout << "10.875 km, filtered " << blend[0] * 255 << " dBZ, alpha "
            << blend[3] << ", nearest " << gate(10.875f, 0, 0).value()
            << " dBZ\n";
  if (!(std::abs(blend[0] * 255 - 45) < 1e-4 && blend[3] == .75f) ||
      gate(10.875f, 0, 0) != 60 || gate(11.125f, 0, 0) ||
      gate(10.25f, 0, 0) != 0)
    throw std::runtime_error("incorrect return near the masked gate");

  double area = 0;
  int flagged = 0, missing = 0;
  for (int ray = 0; ray < 2; ++ray) {
    for (int i = 0; i < 4; ++i) {
      const float km = 10.25f + .5f * i;
      const auto low = gate(km, ray, 0), high = gate(km, ray, 1);
      if (!low || !high) {
        ++missing;
        continue;
      }
      if (*low < 55 || *high < 55)
        continue;
      std::cout << "Ray " << ray + 1 << ", " << km << " km, " << *low << " and "
                << *high << " dBZ\n";
      if (i != ray + 1 || *low != 60 - ray || *high != 56 - ray)
        throw std::runtime_error("wrong storm position or intensity");
      ++flagged;
      const double inner = km - .25, outer = km + .25;
      area += std::numbers::pi * (outer * outer - inner * inner) / 360;
    }
  }
  std::cout << "Possible hail over " << area << " km^2, incomplete gate pairs "
            << missing << '\n';
  // The two marked sectors span 10.5 to 11.5 km on adjacent rays.
  if (missing != 1 || flagged != 2 || !(std::abs(area - 0.191986218) < 1e-8))
    throw std::runtime_error("incorrect two-sweep footprint");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Hail radar failed: " << e.what() << '\n';
  return 1;
}
