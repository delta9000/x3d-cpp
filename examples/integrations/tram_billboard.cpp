// Estimate poster exposure from a fixed bench during a passing tram.
// Each one-second sample covers the centres of four equal-width panels.
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  auto street = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <Viewpoint position="0 0 0"/>
      <VisibilitySensor DEF="Panel" enabled="true" description="Stop poster"
                        center="0 0 -10" size="4 2 0"/>
      <Transform translation="0 0 -10">
        <Shape DEF="Poster"><Rectangle2D size="4 2"/></Shape>
      </Transform>
      <Transform DEF="Tram">
        <Shape><Box size="2 3 .1"/></Shape>
      </Transform>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &ctx = street->context();
  ctx.setSurface({640, 640});
  const auto &nodes = street->scene().defs;
  auto panel = nodes.at("Panel");
  const std::array expected{4, 2, 0, 2, 4};
  double exposure = 0;
  for (int second = 0; second < 5; ++second) {
    if (ctx.writeField(nodes.at("Tram").get(), "translation",
                       x3d::core::SFVec3f{second - 2.f, 0, -5}) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    street->tick(second);
    if (!sdk::readField<bool>(*panel, "isActive").value())
      return 1;
    int clear = 0;
    for (float x : {-1.5f, -.5f, .5f, 1.5f}) {
      const auto hit = ctx.pick({{0, 0, 0}, {x, 0, -10}});
      if (hit.budgetExceeded || !hit.hit)
        return 1;
      clear += hit.node == nodes.at("Poster").get();
    }
    std::cout << second << " s, visible panels " << clear << "/4\n";
    if (clear != expected[second])
      return 1;
    exposure += clear / 4.;
  }
  // Stop the counter while the now unobstructed poster stays in view.
  if (ctx.writeField(panel.get(), "enabled", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  street->tick(5);
  const auto elapsed = sdk::readField<double>(*panel, "exitTime").value();
  std::cout << elapsed << " s in view, " << exposure
            << " equivalent seconds unobstructed\n";
  return !(elapsed == 5 && exposure == 3 &&
           !sdk::readField<bool>(*panel, "isActive").value());
}
