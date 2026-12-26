// Correlate gravel beds in two bottom-up borehole logs sampled every 2 m.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <utility>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = [](const sdk::FontKey &key) {
    if (key.family != "Strata" || key.language != "en")
      return sdk::GlyphResult::makeFailed();
    sdk::GlyphMetrics sample;
    sample.advanceEm = 1;
    return sdk::GlyphResult::makeReady(sample);
  };
  auto logs = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <LayerSet order="1"><LayoutLayer pickable="false">
      <Shape><Text DEF="Beds" string='"SLG" "GRS"'>
        <ScreenFontStyle pointSize="10" spacing="1.5" horizontal="false" leftToRight="false"
          topToBottom="false" family='"Strata"' language="en"/>
      </Text></Shape>
    </LayoutLayer></LayerSet>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      std::move(options));
  const auto beds = logs->scene().defs.at("Beds");
  const auto labels =
      sdk::readField<x3d::core::MFString>(*beds, "string").value();
  for (float density : {1.f, 2.f}) {
    logs->context().setSurface({800, 600, density});
    logs->tick(density);
    const auto frame = logs->fullSnapshot();
    const auto &item = logs->extractor().item(frame.added.at(0));
    const auto extent =
        sdk::readField<x3d::core::SFVec2f>(*beds, "textBounds").value();
    if (!item.mesh || item.mesh->positions.size() != 24 || extent.y != 30)
      return 1;
    // The orthographic view spans two world units vertically.
    auto gravel = [&](std::size_t well) {
      const auto index = well * 3 + labels.at(well).find('G');
      const auto p = item.worldTransform.transformPoint(
          item.mesh->positions.at(4 * index));
      return x3d::core::SFVec2f{300 * p.x, 300 * p.y};
    };
    const auto east = gravel(0), west = gravel(1);
    const float rise = east.y - west.y;
    const float metres = rise * 6 / (extent.y * density);
    std::cout << density << " px/pt, beds separated by " << rise
              << " px vertically, east rises " << metres << " m\n";
    if (!(std::abs(east.x - west.x - 15 * density) < 0.001f &&
          std::abs(rise - 20 * density) < 0.001f &&
          std::abs(metres - 4) < 0.001f))
      return 2;
  }
}
