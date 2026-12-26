// Count ratchet clicks on an on-screen bicycle shifter. The paddle
// returns home between strokes, while the selected gear persists.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;
int main() {
  sdk::SessionOptions opt;
  opt.interaction.pointingSensors = true;
  auto bike =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene><Group>
<PlaneSensor DEF="Paddle" description="Upshift" enabled="false" autoOffset="false"
 axisRotation="0 0 1 1.570796327" offset="0 .01 0" minPosition=".01 0" maxPosition=".03 0">
 <MetadataFloat containerField="metadata" name="pitch" reference="urn:ratchet:m" value=".01"/>
</PlaneSensor>
<Shape><Box size=".04 .04 .02"/></Shape>
</Group></Scene></X3D>)",
                                                     sdk::Encoding::XML),
                                  opt);
  auto paddle = bike->scene().defs.at("Paddle");
  auto tag = sdk::readField<x3d::core::SFNode>(*paddle, "metadata").value();
  float pitch = sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  auto &ctx = bike->context();
  bike->tick(0);
  ctx.setPointerPresent(true);
  int t = 0;
  auto point = [&](float x, float y, bool down) {
    ctx.setPointer({{x, y, 1}, {0, 0, -1}});
    ctx.setPointerButton(down);
    bike->tick(++t * .05);
    return sdk::readField<bool>(*paddle, "isActive").value();
  };
  if (point(0, 0, true) || point(0, 0, false))
    return 1;
  if (ctx.writeField(paddle.get(), "enabled", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  int gear = 1;
  for (float y : {.04f, .012f}) {
    if (!point(0, 0, true) || !point(.05f, y, true) || point(.05f, y, false))
      return 3;
    auto end = sdk::readField<SFVec3f>(*paddle, "translation_changed").value();
    auto rest = sdk::readField<SFVec3f>(*paddle, "offset").value();
    if (!(std::abs(end.x) < 1e-6 && rest.y == .01f))
      return 4;
    gear += int(std::floor((end.y - rest.y) / pitch + 1e-5));
    std::cout << sdk::readField<std::string>(*paddle, "description").value()
              << " " << (end.y - rest.y) * 1000 << " mm to gear " << gear
              << "\n";
    if (gear != (y > .02f ? 3 : 4))
      return 5;
  }
  return 0;
}
