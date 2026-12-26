// Proof two 40 mm square films for a clear sticker. White ink should
// sit under every colour dot, leaving the same transparent window.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
namespace {
constexpr auto films = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform translation="-0.025 0 0"><Shape><Appearance>
    <PixelTexture image="2 2 2 0xff00 0xffff 0xff55 0xffaa"/>
  </Appearance><Rectangle2D DEF="Sheet" size="0.04 0.04"/></Shape></Transform>
  <Transform translation="0.025 0 0"><Shape><Appearance>
    <PixelTexture image="2 2 4 0xff000000 0x0000ffff 0xf0641455 0x00a0c8aa"/>
  </Appearance><Rectangle2D USE="Sheet"/></Shape></Transform>
</Scene></X3D>)";

// The press reads rows from the top. SFImage starts at bottom left and
// stores one byte per component. Two components mean grey and alpha.
using Pixel = std::array<int, 4>;
Pixel sample(const x3d::core::SFImage &image, int column, int row) {
  const int stride = image.numComponents;
  const auto offset =
      ((image.height - 1 - row) * image.width + column) * stride;
  const auto &data = image.data;
  const int red = data.at(offset);
  if (stride == 2)
    return {red, red, red, data.at(offset + 1)};
  return {red, data.at(offset + 1), data.at(offset + 2), data.at(offset + 3)};
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(films, sdk::Encoding::XML));
  auto &extractor = session->extractor();
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("expected both films");

  constexpr Pixel artwork[] = {
      {240, 100, 20, 85}, {0, 160, 200, 170}, {255, 0, 0, 0}, {0, 0, 255, 255}};
  std::array<double, 2> coverage{};
  for (const auto id : frame.added) {
    const auto &item = extractor.item(id);
    const bool colour = item.worldTransform.transformPoint({}).x > 0;
    const auto &material = item.material;
    if (!material.blended() || material.textures.size() != 1)
      throw std::runtime_error("missing translucent film");
    const auto &texture = material.textures.front();
    // resolvedPixels describes URL loads. Inline samples live on the ref.
    const auto &image = texture.inlinePixels;
    if (texture.source != sdk::TextureRef::Source::Inline || image.width != 2 ||
        image.height != 2 || image.numComponents != (colour ? 4 : 2))
      throw std::runtime_error("unexpected film format");

    const auto size = extractor.localBounds(id).size();
    const double dotArea = 1e6 * size.x * size.y / 4;
    for (int i = 0; i < 4; ++i) {
      const auto dot = sample(image, i % 2, i / 2);
      const auto target =
          colour ? artwork[i] : Pixel{255, 255, 255, artwork[i][3]};
      if (dot != target)
        throw std::runtime_error("wrong ink or registration at dot " +
                                 std::to_string(i));
      coverage[colour] += dotArea * dot[3] / 255.0;
    }
  }
  if (!(std::abs(coverage[0] - 800) < 0.001 &&
        std::abs(coverage[1] - 800) < 0.001))
    throw std::runtime_error("unexpected equivalent ink area");

  sdk::GltfWriteReport report;
  const auto proof = sdk::writeGlb(extractor, frame.added, {}, &report);
  if (proof.empty() || report.embeddedImages != 2 || report.externalImages ||
      report.droppedTextures || report.unmappedTextureSlots)
    throw std::runtime_error("incomplete GLB proof");
  std::cout << "Equivalent coverage (mm^2): white " << coverage[0]
            << ", colour " << coverage[1]
            << "\nGLB proof: " << report.embeddedImages << " embedded images, "
            << proof.size() << " bytes\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Print proof failed: " << e.what() << '\n';
  return 1;
}
