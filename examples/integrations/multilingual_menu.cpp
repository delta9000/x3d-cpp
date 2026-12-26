// Check two translations against a 150 mm menu column. A synthetic local
// font cache supplies only metrics, so this example opens no font files.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto menu = R"(<X3D profile="Full" version="4.1"><Scene>
    <FontLibrary DEF="Tea" family="TeaHouse" url='"new.ttf" "cached.ttf"'/>
    <FontLibrary family="Decorative" url='"extra.ttf"' load="false"/>
    <Shape><Text DEF="Spanish" string='"Té"'>
      <FontStyle language="es" family='"TeaHouse" "SANS"' size="0.1"/>
    </Text></Shape>
    <Transform translation="0 -0.15 0">
      <Shape><Text DEF="Korean" string='"차류"'>
        <FontStyle language="ko" family='"TeaHouse" "SANS"' size="0.1"/>
      </Text></Shape>
    </Transform>
  </Scene></X3D>)";

  std::optional<sdk::FontLibraryDesc> available;
  sdk::FontMetrics metrics = [&](const sdk::FontKey &key) {
    sdk::GlyphMetrics cell;
    if (key.family == "SANS")
      cell.advanceEm = 0.5f;
    else if (available && key.family == available->family &&
             key.language == "ko" &&
             std::ranges::find(available->scopes, key.scope) !=
                 available->scopes.end())
      cell.advanceEm = 1.f;
    else
      return sdk::GlyphResult::makeFailed();
    return sdk::GlyphResult::makeReady(cell);
  };
  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = metrics;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(menu, sdk::Encoding::XML), std::move(options));
  auto &feed = session->extractor();
  session->tick(0);
  const auto first = session->fullSnapshot();
  const auto libraries = feed.fontLibraries();
  if (first.added.size() != 2 || libraries.size() != 1 ||
      libraries.front().node != session->scene().defs.at("Tea").get() ||
      libraries.front().family != "TeaHouse" ||
      libraries.front().urls !=
          std::vector<std::string>{"new.ttf", "cached.ttf"})
    throw std::runtime_error("wrong menu or font candidates");

  auto check = [&](const char *stage, float expectedKorean) {
    for (const auto *name : {"Spanish", "Korean"}) {
      const auto text = session->scene().defs.at(name);
      const auto lines =
          sdk::readField<x3d::core::MFVec2f>(*text, "lineBounds");
      if (!lines || lines->size() != 1)
        throw std::runtime_error("missing menu line");
      const float width = lines->front().x * 1000;
      const bool korean = text == session->scene().defs.at("Korean");
      if (!(std::abs(width - (korean ? expectedKorean : 100.f)) < 0.01f))
        throw std::runtime_error("wrong label width");
      std::cout << stage << ", " << name << " " << width << " mm, overflow "
                << std::max(width - 150.f, 0.f) << " mm\n";
    }
  };
  check("fallback", 100);

  // Only the second candidate is in the kiosk's cache.
  for (const auto &url : libraries.front().urls)
    if (url == "cached.ttf") {
      available = libraries.front();
      break;
    }
  const auto korean = session->scene().defs.at("Korean");
  const auto request = sdk::textGlyphRequest(*korean, metrics);
  if (!request || request->resolvedFamily != "TeaHouse" ||
      request->language != "ko" || request->codepoints.size() != 2)
    throw std::runtime_error("local alias did not resolve");

  // A fresh family probe can see the new metrics before the layout does.
  session->tick(1);
  if (!session->delta().updatedGeometry.empty())
    throw std::runtime_error("unexpected mesh update before invalidation");
  check("cached layout", 100);
  feed.invalidateText();
  if (session->delta().updatedGeometry.empty() ||
      !(std::abs(feed.sceneWorldBounds().size().x - 0.2f) < 1e-5f))
    throw std::runtime_error("missing text refresh");
  // Geometry can change in the same tick. Text output events need another.
  check("mesh refreshed", 100);
  session->tick(2);
  session->delta();
  check("refreshed layout", 200);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Multilingual menu: " << error.what() << '\n';
  return 1;
}
