// Partition one pass of sound across two print shop baffles.
// Assume 1 mW/m² incident on axis-aligned panels. Untreated area is
// outside this balance, and the coefficients are intensity fractions.
#include "x3d/sdk.hpp"

#include <iostream>

namespace sdk = x3d::sdk;
struct Balance {
  float absorbed{}, scattered{}, transmitted{}, reflected{};
  bool operator==(const Balance &) const = default;
};
int main() {
  constexpr auto shop = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><AcousticProperties DEF="Felt" description="Felt liner"
       enabled="true" absorption="0.5" diffuse="0.25" refraction="0.125" specular="0.125"/>
    </Appearance><Rectangle2D size="3 2"/></Shape>
    <Transform translation="2 0 0"><Shape><Appearance>
      <AcousticProperties USE="Felt"/></Appearance><Rectangle2D size="1 2"/></Shape>
    </Transform>
    <Transform translation="-3 0 0"><Shape><Appearance>
      <AcousticProperties enabled="false" description="Bare wall" absorption="1"/>
    </Appearance><Rectangle2D size="3 2"/></Shape></Transform>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(shop, sdk::Encoding::XML));
  const auto &feed = s->extractor();
  if (s->fullSnapshot().added.size() != 3)
    return 1;
  const auto account = [&] {
    Balance power;
    for (auto id : feed.placementOrder()) {
      const auto &surface = feed.item(id).material.acoustic.value();
      if (!surface.enabled)
        continue;
      auto size = feed.localBounds(id).size();
      const float incident = size.x * size.y;
      power.absorbed += incident * surface.absorption;
      power.scattered += incident * surface.diffuse;
      power.transmitted += incident * surface.refraction;
      power.reflected += incident * surface.specular;
    }
    return power;
  };
  const auto before = account();
  auto *liner = s->scene().defs.at("Felt").get();
  if (before != Balance{4, 2, 1, 1} || feed.materialDepsOf(liner).size() != 2)
    return 2;
  if (s->context().writeField(liner, "enabled", false) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  s->tick(1);
  const auto edit = s->delta();
  std::cout << "Absorbed " << before.absorbed << " mW, scattered "
            << before.scattered << " mW, transmitted " << before.transmitted
            << " mW, reflected " << before.reflected << " mW. Disabled "
            << edit.updatedMaterial.size() << " panels\n";
  return edit.updatedMaterial.size() != 2 || !edit.updatedGeometry.empty() ||
         account() != Balance{} || feed.placementOrder().size() != 3;
}
