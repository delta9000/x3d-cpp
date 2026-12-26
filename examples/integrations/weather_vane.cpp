// A marina display refreshes a wind arrow from a local symbol font.
// Its three in-memory revisions select different cells of the same atlas.
#include "x3d/sdk.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <utility>
namespace sdk = x3d::sdk;

int main() {
  constexpr std::array<int, 3> sectors{0, 2, 1}; // N, E, NE in 45 degree steps.
  std::uint64_t loaded = 0;
  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = [&](const sdk::FontKey &key) {
    if (key.family != "Vane")
      return sdk::GlyphResult::makeFailed();
    sdk::GlyphMetrics arrow;
    arrow.advanceEm = 1;
    arrow.atlas = 12;
    arrow.hasAtlasUv = true;
    arrow.u0 = sectors.at(loaded) / 8.f;
    arrow.u1 = arrow.u0 + 0.125f;
    arrow.v1 = 1;
    return sdk::GlyphResult::makeReady(arrow);
  };
  auto sign = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <FontLibrary family="Vane" description="Current wind direction" url='"memory:vane"'
      autoRefresh="2" autoRefreshTimeLimit="4"/>
    <Shape><Text string='"W"'><ScreenFontStyle family='"Vane"' pointSize="24"/></Text></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      std::move(options));
  auto &feed = sign->extractor();
  sign->tick(0);
  const auto id = sign->fullSnapshot().added.at(0);
  const auto degrees = [&] {
    const auto &m = feed.item(id).mesh;
    if (!m || m->atlas != 12 || m->positions.size() != 4)
      return -1;
    return int(m->texcoords.at(0).x * 360);
  };
  if (degrees() != 0)
    return 1;
  constexpr std::array<int, 7> expected{0, 0, 90, 90, 45, 45, 45};
  for (int t = 1; t <= 6; ++t) {
    sign->tick(t);
    const auto font = feed.fontLibraries().at(0);
    if (font.urls.at(0) != "memory:vane")
      return 2;
    if (font.refreshGeneration != loaded) {
      if (degrees() != expected[t - 1])
        return 3;
      loaded = font.refreshGeneration;
      feed.invalidateGlyphs(12);
    }
    const auto frame = sign->delta();
    std::cout << t << " s, revision " << loaded << ", bearing " << degrees()
              << " degrees\n";
    if (degrees() != expected[t] ||
        frame.updatedGeometry.size() != std::size_t(t == 2 || t == 4))
      return 4;
  }
  return loaded != 2;
}
