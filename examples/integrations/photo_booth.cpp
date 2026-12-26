// A souvenir booth charges only for releases over its print button.
// Replay a brief disconnect and three clicks queued before the next frame.
#include "x3d/sdk.hpp"
#include <any>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto booth = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Group>
      <TouchSensor DEF="Print" enabled="true" description="Print one strip"/>
      <Shape><Box size=".12 .06 .01"/></Shape>
    </Group>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  auto &ctx = booth->context();
  const auto button = booth->scene().defs.at("Print");
  std::vector<double> receipts;
  const auto listener =
      ctx.observe(button.get(), "touchTime", [&](const auto &event) {
        receipts.push_back(std::any_cast<double>(event.value));
      });
  auto point = [&](float x) { ctx.setPointer({{x, 0, 1}, {0, 0, -1}}); };
  ctx.setPointerPresent(true);
  point(0);
  booth->tick(0);
  ctx.setPointerButton(true);
  booth->tick(0.1);
  ctx.setPointerPresent(false);
  booth->tick(0.2);
  if (sdk::readField<bool>(*button, "isOver") != false ||
      sdk::readField<bool>(*button, "isActive") != true)
    return 1;
  // A lost button-up needs a synthetic release while still off the display.
  ctx.setPointerButton(false);
  booth->tick(0.3);
  if (!receipts.empty() || sdk::readField<bool>(*button, "isActive") != false)
    return 2;
  ctx.setPointerPresent(true);
  for (float releaseX : {0.02f, 0.08f, 0.f}) {
    point(0);
    ctx.setPointerButton(true);
    point(releaseX);
    ctx.setPointerButton(false);
  }
  for (int frame = 1; frame <= 6; ++frame) {
    booth->tick(frame);
    if (sdk::readField<bool>(*button, "isActive") != (frame % 2 == 1))
      return 3;
  }
  ctx.removeListener(listener);
  const auto charge = receipts.size() * 150;
  std::cout << receipts.size() << " strips, " << charge << " cents due, "
            << ctx.pointerState().edges.size() << " button changes pending\n";
  return receipts != std::vector<double>{2, 6} || charge != 300 ||
         !ctx.pointerState().edges.empty();
}
