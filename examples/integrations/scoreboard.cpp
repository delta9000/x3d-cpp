// Preflight a race to 100 points on a split scoreboard. A fixed-width
// broadcast mask can make unequal scores look tied on a larger display.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto board = R"(<X3D profile="Full" version="4.0"><Scene>
    <LayerSet order="1"><LayoutLayer>
      <Layout DEF="Mask" sizeUnits='"PIXEL"' size="960 64"/>
      <LayoutGroup>
        <Viewport containerField="viewport" clipBoundary="0 0.5 0 1"/>
        <Layout align='"RIGHT" "CENTER"' sizeUnits='"FRACTION" "PIXEL"'
                size="0.75 32" scaleMode='"FRACTION"'/>
        <Shape DEF="Home">
          <Appearance><Material emissiveColor="0.1 0.6 1"/></Appearance>
          <Rectangle2D size="1 1"/>
        </Shape>
      </LayoutGroup>
      <LayoutGroup>
        <Viewport containerField="viewport" clipBoundary="0.5 1 0 1"/>
        <Layout align='"LEFT" "CENTER"' sizeUnits='"FRACTION" "PIXEL"'
                size="0.50 32" scaleMode='"FRACTION"'/>
        <Shape DEF="Away">
          <Appearance><Material emissiveColor="1 0.5 0.1"/></Appearance>
          <Rectangle2D size="1 1"/>
        </Shape>
      </LayoutGroup>
    </LayoutLayer></LayerSet>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(board, sdk::Encoding::XML));
  auto &ctx = session->context();
  auto &feed = session->extractor();
  const auto home = session->scene().defs.at("Home");
  double time = 0;
  auto measure = [&](int w, int h, int mask, int homePixels, int awayPixels) {
    ctx.setSurface({w, h});
    session->tick(time++);
    const auto frame = session->fullSnapshot();
    float left = -1, right = -1;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      if (item.path.empty())
        throw std::runtime_error("missing team identity");
      const bool isHome = item.path.back() == home.get();
      const auto view = sdk::viewportRegion(item.viewport, w, h);
      const auto visible = intersect(view, sdk::clipRegion(item.clip, w, h));
      if (view.x != (isHome ? 0 : w / 2) || view.width != w / 2 ||
          view.height != h || visible.width != mask / 2 || visible.height != 64)
        throw std::runtime_error("wrong score window");

      // Each half has its own orthographic projection. The shorter axis
      // spans two metres, even where the layer mask clips the bar.
      const float pixels = std::min(view.width, view.height) / 2.f;
      const auto bar = feed.localBounds(id).transformed(item.worldTransform);
      const float origin = view.x + view.width / 2.f;
      const float lo = origin + bar.min.x * pixels;
      const float hi = origin + bar.max.x * pixels;
      if (bar.empty ||
          !(std::abs((isHome ? hi : lo) - w / 2.f) < 0.01f &&
            std::abs(bar.size().y * pixels - 32) < 0.01f &&
            std::abs(hi - lo - view.width * (isHome ? 0.75f : 0.5f)) < 0.01f))
        throw std::runtime_error("score bars shifted or stretched");
      (isHome ? left : right) = std::min(hi, float(visible.x + visible.width)) -
                                std::max(lo, float(visible.x));
    }
    std::cout << w << "x" << h << ", mask " << mask << " px, 75 to 50 shows "
              << left << " vs " << right << " px\n";
    if (frame.added.size() != 2 || !(std::abs(left - homePixels) < 0.01f &&
                                     std::abs(right - awayPixels) < 0.01f))
      throw std::runtime_error("wrong visible score");
  };
  measure(1280, 720, 960, 480, 320);
  measure(1920, 1080, 960, 480, 480);
  const auto mask = session->scene().defs.at("Mask");
  if (ctx.postEvent(mask.get(), "set_size", x3d::core::MFFloat{1920, 64}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("mask resize rejected");
  measure(1920, 1080, 1920, 720, 480);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Scoreboard: " << error.what() << '\n';
  return 1;
}
