// A fisheye cloud recorder needs the solid angle inside its 50%
// transmission contour. Bind a narrower rain hood, then retract it.
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  auto dome = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><head>
<unit category="angle" name="degree" conversionFactor=".017453292519943295"/></head><Scene>
<Background DEF="Open" skyAngle="45 75" skyColor="1 1 1 1 1 1 0 0 0">
 <MetadataFloat DEF="Contour" containerField="metadata" name="threshold" reference="urn:fisheye:transmission" value=".5"/>
</Background>
<TextureBackground DEF="Hood" skyAngle="20 40" skyColor="1 1 1 .8 .8 .8 .2 .2 .2"/>
</Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &defs = dome->scene().defs;
  const auto threshold =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*defs.at("Contour"))
          .getValue()
          .at(0);
  for (int pass = 0; pass < 3; ++pass) {
    if (pass &&
        dome->context().postEvent(defs.at("Hood").get(), "set_bind",
                                  pass == 1) != sdk::FieldWriteResult::Ok)
      return 1;
    dome->tick(pass);
    auto &feed = dome->extractor();
    const auto mask = feed.background();
    if (mask.node != defs.at(pass == 1 ? "Hood" : "Open").get() ||
        feed.background().backgroundChanged)
      return 1;
    const auto hi = mask.skyColor.at(1).g, lo = mask.skyColor.at(2).g;
    if (!(lo < threshold && threshold < hi))
      return 1;
    // RuntimeSession has converted the two stops from degrees to radians.
    const auto rim = std::lerp(mask.skyAngle.at(0), mask.skyAngle.at(1),
                               (hi - threshold) / (hi - lo));
    const auto steradians = 2 * std::numbers::pi * (1 - std::cos(rim));
    std::cout << mask.node->getDEF() << " aperture " << steradians << " sr\n";
    if (!(std::abs(steradians - (pass == 1 ? .841787 : std::numbers::pi)) <
          1e-5))
      return 1;
  }
  return 0;
}
