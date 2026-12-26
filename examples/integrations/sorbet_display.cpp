// Hold the last complete sorbet freezer readout through a font atlas migration.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;

int main() {
  sdk::GlyphAtlasId symbolPage = 8;
  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = [&](const sdk::FontKey &key) {
    sdk::GlyphMetrics glyph;
    glyph.advanceEm = key.codepoint == U'°' ? 0.25f : 0.5f;
    glyph.hasAtlasUv = true;
    glyph.atlas = key.codepoint == U'°' ? symbolPage : 8;
    const std::u32string symbols = U"A−45°C";
    const auto i = symbols.find(key.codepoint);
    if (i == symbols.npos)
      return sdk::GlyphResult::makeFailed();
    glyph.u0 = float(i) / 8;
    glyph.u1 = glyph.u0 + 0.125f;
    glyph.v1 = 1;
    return sdk::GlyphResult::makeReady(glyph);
  };
  auto display = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Text DEF="Dial" string='"−4°C"'><FontStyle size="0.02"/></Text></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      std::move(options));
  const auto dial = display->scene().defs.at("Dial");
  display->tick(0);
  const auto id = display->fullSnapshot().added.at(0);
  auto &feed = display->extractor();
  // Keep an immutable copy of the last frame's mesh alongside the old page.
  auto frozen = feed.item(id).mesh;
  if (!frozen || frozen->texcoords.at(4).x != 0.25f)
    return 1;
  symbolPage = 9;
  feed.invalidateGlyphs(8);
  if (display->context().postEvent(dial.get(), "set_string",
                                   x3d::core::MFString{"−5°C"}) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  display->tick(1);
  const auto gap = display->delta();
  const auto size =
      sdk::readField<x3d::core::SFVec2f>(*dial, "textBounds").value();
  if (gap.removed.size() != 1 || gap.removed.front() != id ||
      !gap.added.empty() || !(std::abs(size.x - 0.035f) < 1e-6f) ||
      frozen->positions.size() != 16)
    return 3;
  symbolPage = 8;
  feed.invalidateGlyphs(9);
  display->tick(2);
  const auto ready = display->delta();
  if (ready.added.size() != 1)
    return 4;
  const auto fresh = feed.item(ready.added.front()).mesh;
  if (!fresh || fresh->atlas != 8 || fresh->positions.size() != 16 ||
      fresh->texcoords.at(4).x != 0.375f)
    return 5;
  std::cout << size.x * 1000 << " mm layout during outage, held "
            << frozen->positions.size() / 4 << " glyphs for "
            << display->context().now() - 1 << " s before new reading\n";
}
