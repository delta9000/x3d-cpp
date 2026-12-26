// Estimate the longest unbroken wing marking in a moth survey viewer.
// The row crosses a 16 mm span. A translucent margin can join two bands.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto wing = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance DEF="Threshold" alphaMode="MASK" alphaCutoff=".5">
      <UnlitMaterial transparency=".25" emissiveTextureMapping="stripe">
        <PixelTexture containerField="emissiveTexture"
          image="8 1 2 0xff00 0xffff 0xffff 0xffaa 0xffff 0xffa9 0xffff 0xff00"/>
      </UnlitMaterial>
    </Appearance><Rectangle2D size=".016 .002"/></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(wing, sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto id = frame.added.front();
  auto longest = [&]() {
    const auto &m = s->extractor().item(id).material;
    if (m.alphaMode != sdk::AlphaMode::Mask || !m.alphaTexture() || m.blended())
      return -1.;
    const auto &t = m.textures.at(0);
    const auto &row = t.inlinePixels;
    if (t.texCoordMapping != "stripe" || row.numComponents != 2 ||
        row.width != 8)
      return -1.;
    int longestRun = 0, run = 0;
    for (int x = 0; x < row.width; ++x) {
      const auto alpha = m.toRGBA().a * row.data.at(2 * x + 1) / 255.;
      run = alpha >= m.alphaCutoff ? run + 1 : 0;
      longestRun = std::max(longestRun, run);
    }
    return 1000. * s->extractor().localBounds(id).size().x * longestRun /
           row.width;
  };
  // Byte 170 gives exactly half coverage after material opacity.
  const auto connected = longest();
  auto *test = s->scene().defs.at("Threshold").get();
  if (s->context().writeField(test, "alphaCutoff", .51f) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  auto change = s->delta();
  if (change.updatedMaterial.size() != 1 || !change.updatedGeometry.empty())
    return 1;
  const auto split = longest();
  std::cout << "Longest wing stripe at 50% and 51% cutoff, " << connected
            << " mm and " << split << " mm\n";
  return std::abs(connected - 8) < 1e-5 && std::abs(split - 4) < 1e-5 ? 0 : 1;
}
