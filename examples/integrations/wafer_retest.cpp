// Match the same four dies across two probe runs. A green pixel passes.
// Both stations reuse the local filename and display each map twice.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <bit>
#include <iostream>
#include <map>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto review = R"(<X3D profile="Full" version="4.0"><Scene>
    <Inline url='"initial/map.x3dj"'/>
    <Transform translation="3 0 0"><Inline url='"retest/map.x3dj"'/></Transform>
  </Scene></X3D>)";
  const std::string panel =
      R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
    {"Shape":{"@DEF":"Board","-appearance":{"Appearance":{"-texture":{"ImageTexture":{"@url":["bin.raw"]}}}},
      "-geometry":{"Box":{"@size":[2,2,0.01]}}}},
    {"Transform":{"@translation":[0,3,0],"-children":[{"Shape":{"@USE":"Board"}}]}}
  ]}}})";
  auto files = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::Inline ||
            (url != "initial/map.x3dj" && url != "retest/map.x3dj"))
          return sdk::AssetResult::makeFailed();
        return sdk::AssetResult::makeReady({panel.begin(), panel.end()});
      });
  int decodes = 0;
  sdk::SessionOptions opts;
  opts.textureResolverWithBase = [&](const std::string &file,
                                     const std::string &base) {
    if (file != "bin.raw" || (base != "initial" && base != "retest"))
      return sdk::TexturePixelResult::makeFailed();
    ++decodes;
    const auto bins =
        base == "initial" ? std::array{1, 0, 0, 1} : std::array{0, 1, 1, 1};
    sdk::TexturePixels map;
    map.width = map.height = 2;
    for (auto pass : bins)
      map.rgba.insert(map.rgba.end(),
                      {static_cast<unsigned char>(pass ? 0 : 255),
                       static_cast<unsigned char>(pass ? 255 : 0), 0, 255});
    return sdk::TexturePixelResult::makeReady(std::move(map));
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(review, sdk::Encoding::XML, "", files.proto,
                         files.inlineScene),
      opts);
  std::map<std::string, unsigned> masks;
  const auto frame = s->fullSnapshot();
  for (auto id : frame.added) {
    auto &tex = s->extractor().item(id).material.textures.at(0);
    if (!tex.resolvedPixels.ready())
      return 1;
    for (unsigned i = 0; i < 4; ++i)
      if (tex.resolvedPixels.pixels->rgba.at(4 * i + 1) == 255)
        masks[tex.baseUrl] |= 1u << i;
  }
  auto a = masks.at("initial"), b = masks.at("retest");
  const auto recovered = std::popcount(b & ~a), lost = std::popcount(a & ~b);
  std::cout << decodes << " decodes for " << frame.added.size() << " boards, "
            << recovered << " dies recovered, " << lost << " lost\n";
  return decodes == 2 && frame.added.size() == 4 && recovered == 2 && lost == 1
             ? 0
             : 1;
}
