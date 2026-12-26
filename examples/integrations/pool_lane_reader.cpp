// A synthetic pool camera distinguishes red and blue lane markers in
// coloured spray. Compare the clear inspection port with the open view.
#include "RenderPlacement.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;
int main() {
  auto pool = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <Viewpoint position="0 0 0"/>
      <Group>
        <LocalFog color="1 .2 0" visibilityRange="10"/>
        <Group>
          <LocalFog DEF="Port" enabled="true" color="0 0 0" visibilityRange="0"/>
          <Transform translation="-3 0 -4">
            <Shape><Appearance><UnlitMaterial emissiveColor="0 0 1"/></Appearance><Sphere radius=".1"/></Shape>
          </Transform>
          <Transform translation="3 0 -4">
            <Shape><Appearance><UnlitMaterial emissiveColor="1 0 0"/></Appearance><Sphere radius=".1"/></Shape>
          </Transform>
        </Group>
      </Group>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &feed = pool->extractor();
  pool->tick(0);
  const auto frame = pool->fullSnapshot();
  if (frame.added.size() != 2)
    return 1;
  for (int open = 0; open < 2; ++open) {
    if (open) {
      if (pool->context().writeField(pool->scene().defs.at("Port").get(),
                                     "enabled",
                                     false) != sdk::FieldWriteResult::Ok)
        return 1;
      pool->tick(1);
      if (!pool->delta().fogChanged)
        return 1;
    }
    int red = 0, blue = 0;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      const auto fog =
          extract::fogOfItem(item, feed.fog(), feed.snapshotLocalFogs());
      const auto p = item.worldTransform.transformPoint({});
      const auto w = extract::fogInterpolant(false, fog.visibilityRange,
                                             std::hypot(p.x, p.y, p.z));
      const auto dye = item.material.emissive;
      const auto score = std::lerp(fog.color.r - fog.color.b, dye.r - dye.b, w);
      // A tie is an unreadable marker. Never award it to either lane.
      red += score > .01f;
      blue += score < -.01f;
      if (!(std::abs(score - (p.x > 0 ? 1 : open ? 0 : -1)) < .001))
        return 1;
    }
    std::cout << (open ? "Spray" : "Port") << ", " << red << " red, " << blue
              << " blue, " << 2 - red - blue << " unreadable markers\n";
    if (red != 1 || blue != 1 - open)
      return 1;
  }
}
