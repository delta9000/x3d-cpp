// Two tapestry cases have identical, separately shielded lamps.
// The synthetic calibration gives 100 lux for unit white intensity
// at a normally illuminated test patch. Ignore indirect light.
#include "x3d/sdk.hpp"

#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto gallery = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <DirectionalLight DEF="Room" direction="0 0 -1" on="true" intensity=".25"
         global="true" color="1 1 1"/>
      <Group DEF="Case">
        <PointLight global="false" color="1 1 1" location="0 0 2"
         attenuation="1 0 .25" intensity=".5" radius="8" ambientIntensity="0"/>
        <Shape><Rectangle2D size="2 3"/></Shape>
      </Group>
      <Transform translation="3 0 0"><Group USE="Case"/></Transform>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &feed = gallery->extractor();
  const auto ids = gallery->fullSnapshot().added;
  if (ids.size() != 2)
    return 1;
  auto lux = [&](const sdk::LightFrame &frame, sdk::RenderItemId id) {
    const auto patch = feed.item(id).worldTransform.transformPoint({});
    float sum = 0;
    for (auto index : frame.lightsOf(id)) {
      const auto &l = frame.lights.at(index);
      sum += 100 * l.color.g * l.intensity * sdk::lightFalloff(l, patch);
    }
    return sum;
  };
  const auto day = feed.lightFrame();
  if (day != feed.lightFrame() || day->lights.size() != 3 ||
      day->lightsOf(ids.front()) == day->lightsOf(ids.back()))
    return 2;
  auto *room = gallery->scene().defs.at("Room").get();
  if (gallery->context().writeField(room, "on", false) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  gallery->tick(4 * 3600);
  const auto dusk = gallery->delta();
  const auto night = feed.lightFrame();
  if (!dusk.lightsChanged || !dusk.updatedMaterial.empty() ||
      night->revision <= day->revision || night->lights.size() != 2)
    return 4;
  for (auto id : ids) {
    const auto bright = lux(*day, id);
    const auto dim = lux(*night, id);
    const auto dose = bright * 4 + dim * 4;
    std::cout << "Case " << id << ", " << bright << " to " << dim
              << " lx, exposure " << dose << " lx h\n";
    if (day->lightsOf(id).size() != 2 || night->lightsOf(id).size() != 1 ||
        bright != 50 || dim != 25 || dose != 300)
      return 5;
  }
}
