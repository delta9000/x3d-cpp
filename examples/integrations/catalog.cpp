// A rug configurator. The host's swatch store supplies decoded RGBA8 pixels.
// Visitors can change the weave without reloading the product's mesh.
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto product = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape>
    <Appearance>
      <ImageTexture DEF="Weave" url='"indigo-hd.png" "indigo.png"'/>
      <TextureTransform scale="20 30"/>
    </Appearance>
    <Box size="2 0.012 3"/>
  </Shape>
</Scene></X3D>)";

// The two patterns have different repeat sizes and channel counts.
const sdk::TexturePixels indigo{2, 1, {27, 40, 89, 255, 231, 224, 208, 255}};
const sdk::TexturePixels ash{1, 2, {96, 96, 96, 255, 180, 180, 180, 255}};
} // namespace

int main() try {
  bool online = false;
  int decodes = 0;
  sdk::SessionOptions options;
  options.textureResolver = [&](const std::string &url) {
    if (url != "indigo.png" && url != "ash.png")
      return sdk::TexturePixelResult::makeFailed(); // No high-res swatch.
    if (!online)
      return sdk::TexturePixelResult::makePending();
    ++decodes;
    return sdk::TexturePixelResult::makeReady(url == "indigo.png" ? indigo
                                                                  : ash);
  };
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(product, sdk::Encoding::XML), std::move(options));
  auto *weave = dynamic_cast<x3d::nodes::ImageTexture *>(
      session->scene().defs.at("Weave").get());
  session->tick(0);
  const auto initial = session->fullSnapshot();
  if (!weave || initial.added.size() != 1)
    throw std::runtime_error("expected one rug with a named weave");
  const auto id = initial.added.front();
  const auto texture = [&]() -> const sdk::TextureRef & {
    return session->extractor().item(id).material.textures.at(0);
  };
  if (!texture().resolvedPixels.pending() || weave->getWidth() != 0)
    throw std::runtime_error(
        "swatch should be pending until the store responds");

  double now = 0;
  const auto check = [&](const std::string &url,
                         const sdk::TexturePixels &pattern, int channels) {
    now += 0.1;
    session->tick(now);
    const auto delta = session->delta();
    if (delta.updatedMaterial != std::vector{id} || !delta.added.empty() ||
        !delta.removed.empty() || !delta.updatedGeometry.empty())
      throw std::runtime_error(
          "expected a material update on the existing rug");
    const auto &ref = texture();
    if (ref.resolvedUrl != url || !ref.resolvedPixels.ready() ||
        ref.resolvedPixels.pixels->rgba != pattern.rgba)
      throw std::runtime_error("unexpected weave pixels for " + url);

    // The session publishes ImageTexture's load outputs on the next tick.
    now += 0.1;
    session->tick(now);
    if (weave->getWidth() != static_cast<int>(pattern.width) ||
        weave->getHeight() != static_cast<int>(pattern.height) ||
        weave->getColorDepth() != channels)
      throw std::runtime_error("wrong swatch metadata for " + url);
    std::cout << url << "  " << weave->getWidth() << "x" << weave->getHeight()
              << "  channels " << weave->getColorDepth() << "  total decodes "
              << decodes << '\n';
  };
  const auto select = [&](const std::string &url) {
    if (session->context().postEvent(weave, "set_url",
                                     x3d::core::MFString{url}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not select " + url);
  };

  online = true;
  check("indigo.png", indigo, 3); // Retry the pending fallback.
  select("ash.png");
  check("ash.png", ash, 1);
  select("indigo.png");
  check("indigo.png", indigo, 3);
  if (decodes != 2)
    throw std::runtime_error("expected the first pattern to stay cached");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Catalog: " << error.what() << '\n';
  return 1;
}
