// Keep a live score pinned 12 pixels from the upper-right corner across
// broadcast, portrait and thumbnail surfaces. Coordinates start at bottom left.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto scoreboard = R"(<X3D profile="Full" version="4.0"><Scene>
    <LayerSet order="1">
      <LayoutLayer>
        <Layout align='"RIGHT" "TOP"' sizeUnits='"PIXEL"' size="160 40"
                offsetUnits='"PIXEL"' offset="-12 -12" scaleMode='"PIXEL"'/>
        <Shape>
          <Text DEF="Score" string='"HOME 0 - 0 AWAY"'>
            <FontStyle size="16" justify='"MIDDLE" "MIDDLE"'/>
          </Text>
        </Shape>
      </LayoutLayer>
    </LayerSet>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scoreboard, sdk::Encoding::XML));
  auto &ctx = session->context();
  auto &feed = session->extractor();
  const auto score = session->scene().defs.at("Score");
  constexpr std::array surfaces{
      sdk::Surface{1920, 1080}, sdk::Surface{1920, 1080},
      sdk::Surface{701, 1233}, sdk::Surface{96, 44}, sdk::Surface{1280, 720}};
  sdk::RenderItemId id = sdk::kInvalidRenderItemId;
  int goals = 0;
  for (auto surface : surfaces) {
    ctx.setSurface(surface);
    const auto caption = "HOME " + std::to_string(goals) + " - 0 AWAY";
    if (goals && ctx.postEvent(score.get(), "set_string",
                               x3d::core::MFString{caption}) !=
                     sdk::FieldWriteResult::Ok)
      throw std::runtime_error("score change rejected");
    session->tick(goals);
    if (!goals) {
      auto initial = session->fullSnapshot();
      if (initial.added.size() != 1)
        throw std::runtime_error("missing scoreboard");
      id = initial.added.front();
    } else {
      const auto delta = session->delta();
      if (goals == 1) {
        if (delta.replacement || delta.updatedGeometry.size() != 1 ||
            delta.updatedGeometry.front() != id)
          throw std::runtime_error("score update missing");
      } else {
        // Resizing the pixel clip replaces the baseline. Even if a numeric
        // ID is reused, release its old placement before uploading again.
        if (delta.replacement != sdk::ReplacementReason::LayoutClip ||
            delta.removed.size() != 1 || delta.removed.front() != id ||
            delta.added.size() != 1)
          throw std::runtime_error("expected a replaced layout clip");
        id = delta.added.front();
      }
    }
    const int w = surface.width, h = surface.height;
    const auto &item = feed.item(id);
    const auto clip = sdk::clipRegion(item.clip, w, h);
    const auto scissor =
        intersect(sdk::viewportRegion(item.viewport, w, h), clip);
    const int left = std::max(0, w - 172), bottom = std::max(0, h - 52);
    if (scissor.x != left || scissor.y != bottom ||
        scissor.width != w - left - 12 || scissor.height != h - bottom - 12)
      throw std::runtime_error("stale scissor");
    // Default orthographic camera spans 2 m on the shorter axis.
    const auto &m = item.worldTransform.m;
    const float ppm = std::min(w, h) / 2.f;
    if (!(std::abs(m[0] * ppm - 1) < 1e-4f &&
          std::abs(m[5] * ppm - 1) < 1e-4f &&
          std::abs(w / 2.f + m[12] * ppm - (w - 92)) < 1e-3f &&
          std::abs(h / 2.f + m[13] * ppm - (h - 32)) < 1e-3f))
      throw std::runtime_error("label moved or changed pixel size");
    auto wrong = sdk::viewportRegion(item.clip, w, h);
    std::cout << w << "x" << h << " " << caption << ", scissor "
              << scissor.width << "x" << scissor.height << " vs floored "
              << wrong.width << "x" << wrong.height << "\n";
    ++goals;
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Live scoreboard: " << error.what() << '\n';
  return 1;
}
