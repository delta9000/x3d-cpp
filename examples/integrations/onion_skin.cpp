// Check the overlap pixel in a stop-motion editor. The previous pose
// is red, the current one blue. Both disks cover the centre pixel.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto artwork = R"(<X3D profile="Full" version="4.1"><Scene>
    <Switch DEF="Ghost" whichChoice="-1" visible="true">
      <Transform translation="-.3 0 0">
        <Shape><Appearance alphaMode="BLEND">
          <UnlitMaterial emissiveColor="1 0 0" transparency=".5"/>
        </Appearance><Disk2D innerRadius="0" outerRadius="1" solid="false"/></Shape>
      </Transform>
    </Switch>
    <Transform translation=".3 0 0">
      <Shape><Appearance alphaMode="BLEND">
        <UnlitMaterial emissiveColor="0 0 1" transparency=".5"/>
      </Appearance><Disk2D outerRadius="1"/></Shape>
    </Transform>
  </Scene></X3D>)";
  auto editor = sdk::RuntimeSession::create(
      sdk::parseDocument(artwork, sdk::Encoding::XML));
  auto &feed = editor->extractor();
  // Source over black in linear RGB, back to front.
  const auto pixel = [&](const auto &order) {
    x3d::core::SFColor rgb{0, 0, 0};
    for (auto id : order) {
      const auto &m = feed.item(id).material;
      if (!m.blended())
        return x3d::core::SFColor{1, 1, 1};
      const auto ink = m.toRGBA();
      rgb.r = rgb.r * (1 - ink.a) + ink.r * ink.a;
      rgb.g = rgb.g * (1 - ink.a) + ink.g * ink.a;
      rgb.b = rgb.b * (1 - ink.a) + ink.b * ink.a;
    }
    return rgb;
  };
  const auto first = editor->fullSnapshot();
  if (first.added.size() != 1 || pixel(first.added).b != .5f)
    return 1;
  auto *ghost = editor->scene().defs.at("Ghost").get();
  if (editor->context().writeField(ghost, "whichChoice", 0) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  editor->tick(1);
  auto add = editor->delta();
  if (add.added.size() != 1 || !add.removed.empty() ||
      feed.placementOrder().size() != 2)
    return 3;
  const auto actual = pixel(feed.placementOrder());
  auto sorted = feed.placementOrder();
  std::sort(sorted.begin(), sorted.end());
  const auto naive = pixel(sorted);
  std::cout << "Overlap red " << actual.r * 100 << "%, blue " << actual.b * 100
            << "%. ID order leaves " << naive.b * 100 << "% blue\n";
  return actual.r != .25f || actual.b != .5f || naive.b != .25f ||
         naive.r != .5f;
}
