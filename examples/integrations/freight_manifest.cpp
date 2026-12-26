// Release a pallet only when both 100 x 50 mm shipping labels decode and
// meet the depot's minimum print density of four dots per millimetre.
#include "x3d/session.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

namespace {
constexpr auto pallet = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape><Appearance><ImageTexture DEF="Route" url='"route.tag"'/></Appearance>
    <Box size="0.1 0.05 0.001"/></Shape>
  <Transform translation="0.11 0 0">
    <Shape><Appearance><ImageTexture DEF="Lot" url='"lot.tag"'/></Appearance>
      <Box size="0.1 0.05 0.001"/></Shape>
  </Transform>
  <LoadSensor DEF="Labels">
    <ImageTexture USE="Route" containerField="children"/>
    <ImageTexture USE="Lot" containerField="children"/>
  </LoadSensor>
</Scene></X3D>)";

bool dispatch(std::uint8_t lotRows) {
  // Each synthetic tag encodes its row count in one byte. A zero is corrupt.
  const std::map<std::string, std::uint8_t> tags{{"route.tag", 200},
                                                 {"lot.tag", lotRows}};
  bool unpacked = false;
  sdk::SessionOptions options;
  options.assetResolver = [&](const std::string &url, sdk::AssetKind kind) {
    if (kind != sdk::AssetKind::Texture || !tags.contains(url))
      return sdk::AssetResult::makeFailed();
    return sdk::AssetResult::makeReady({tags.at(url)});
  };
  options.textureResolver = [&](const std::string &url) {
    if (url == "lot.tag" && !unpacked)
      return sdk::TexturePixelResult::makePending();
    if (!tags.at(url))
      return sdk::TexturePixelResult::makeFailed();
    sdk::TexturePixels pixels;
    pixels.height = tags.at(url);
    pixels.width = 2 * pixels.height;
    pixels.rgba.assign(pixels.width * pixels.height * 4, 255);
    for (unsigned i = 0; i < pixels.width * pixels.height; ++i)
      if ((i % pixels.width) / 4 % 2)
        std::fill_n(pixels.rgba.begin() + 4 * i, 3, 0);
    return sdk::TexturePixelResult::makeReady(std::move(pixels));
  };

  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(pallet, sdk::Encoding::XML), std::move(options));
  const auto &defs = session->scene().defs;
  const auto sensor = defs.at("Labels");
  session->tick(0);
  if (sdk::readField<float>(*sensor, "progress") != 0.5f ||
      sdk::readField<bool>(*sensor, "isActive") != true ||
      sdk::readField<bool>(*sensor, "isLoaded") != false)
    throw std::runtime_error("pending label counted as ready");
  unpacked = true;
  session->tick(0.25);
  const bool loaded = sdk::readField<bool>(*sensor, "isLoaded").value();
  if (loaded != (lotRows != 0) ||
      sdk::readField<bool>(*sensor, "isActive") != false)
    throw std::runtime_error("unexpected label load outcome");
  if (!loaded) {
    std::cout << "Hold pallet, unreadable lot label\n";
    return false;
  }

  // Drive extraction directly. RuntimeSession::fullSnapshot normally forwards
  // these reports for the host. Output fields arrive on the following tick.
  auto &feed = session->extractor();
  feed.fullSnapshot();
  const auto loads = feed.takeTextureLoads();
  sdk::reportTextureLoads(session->context(), loads);
  if (loads.size() != 2 ||
      sdk::readField<std::int32_t>(*defs.at("Lot"), "width") != 0)
    throw std::runtime_error("unexpected texture report count or timing");
  session->tick(0.26);
  const auto density = [&](const char *name, int expectedRows) {
    const auto &image = *defs.at(name);
    const auto width = sdk::readField<std::int32_t>(image, "width").value();
    const auto height = sdk::readField<std::int32_t>(image, "height").value();
    if (sdk::readField<std::int32_t>(image, "colorDepth") != 1 ||
        width != 2 * height || height != expectedRows)
      throw std::runtime_error("wrong thermal label dimensions or channels");
    return std::min(width / 100.0, height / 50.0);
  };
  const double minimum =
      std::min(density("Route", 200), density("Lot", lotRows));
  std::cout << (minimum >= 4 ? "Release" : "Hold") << " pallet, " << minimum
            << " dots/mm minimum\n";
  return minimum >= 4;
}
} // namespace

int main() try {
  if (!dispatch(200) || dispatch(199) || dispatch(0))
    throw std::runtime_error("incorrect dispatch decision");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Freight manifest: " << error.what() << '\n';
  return 1;
}
