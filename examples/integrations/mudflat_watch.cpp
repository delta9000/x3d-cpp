// An intertidal survey labels four equal cells. Each red byte of 128
// or more marks exposed mud. Display the previous map during a delay,
// but only publish fresh samples in the exposure log.
#include "x3d/sdk.hpp"

#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto map = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><ImageTexture url='"memory:tide"' description="Exposed mud"
       load="true" repeatS="false" repeatT="false" autoRefresh="2" autoRefreshTimeLimit="2">
      <TextureProperties boundaryModeS="CLAMP_TO_EDGE" boundaryModeT="CLAMP_TO_EDGE"
       minificationFilter="NEAREST_PIXEL" generateMipMaps="false"/>
    </ImageTexture></Appearance><Rectangle2D size="80 20"/></Shape>
  </Scene></X3D>)";
  sdk::SessionOptions opts;
  int epoch = 0;
  opts.textureResolver = [&](const std::string &url) {
    if (url != "memory:tide")
      return sdk::TexturePixelResult::makeFailed();
    if (epoch == 1)
      return sdk::TexturePixelResult::makePending();
    sdk::TexturePixels p;
    p.width = 4;
    p.height = 1;
    p.rgba = {255, 0, 0, 255, 128, 0, 0, 255, 165, 0, 0, 255, 127, 0, 0, 255};
    if (epoch == 2)
      p.rgba[4] = p.rgba[8] = 0;
    return sdk::TexturePixelResult::makeReady(std::move(p));
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(map, sdk::Encoding::XML), std::move(opts));
  s->tick(0);
  const auto id = s->fullSnapshot().added.at(0);
  auto &feed = s->extractor();
  const auto d = feed.localBounds(id).size();
  int logged = 0;
  const auto read = [&](bool delayed) {
    const auto &t = feed.item(id).material.textures.at(0);
    if (!t.resolvedPixels.ready() || t.refreshPending != delayed || t.repeatS ||
        t.repeatT)
      return -1.f;
    const auto &p = *t.resolvedPixels.pixels;
    int cells = 0;
    for (unsigned i = 0; i < p.width * p.height; ++i)
      cells += p.rgba.at(4 * i) >= 128;
    if (!t.refreshPending)
      ++logged;
    return d.x * d.y * cells / (p.width * p.height);
  };
  const float initial = read(false);
  epoch = 1;
  s->tick(2);
  if (s->delta().updatedMaterial.size() != 1 || read(true) != 1200 ||
      logged != 1)
    return 1;
  epoch = 2;
  s->tick(2.5);
  if (s->delta().updatedMaterial.size() != 1)
    return 2;
  const auto now = read(false);
  s->tick(5);
  std::cout << "Exposed mud " << initial << " to " << now << " m^2, " << logged
            << " fresh surveys\n";
  return !s->delta().updatedMaterial.empty() || logged != 2 ||
         initial != 1200 || now != 400;
}
