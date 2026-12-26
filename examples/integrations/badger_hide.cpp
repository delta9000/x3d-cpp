// A visitor at the badger hide closes a viewing shutter for eight seconds.
// A second visitor extends the blackout without a flash of light.
#include "x3d/sdk.hpp"

#include <any>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  std::vector<double> transitions;
  auto hide = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <TimeSensor DEF="Cover" cycleInterval="8" startTime="1"/>
      <BooleanFilter DEF="Invert"/>
      <PointLight DEF="Viewing"/>
      <ROUTE fromNode="Cover" fromField="isActive" toNode="Invert" toField="set_boolean"/>
      <ROUTE fromNode="Invert" fromField="inputNegate" toNode="Viewing" toField="set_on"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto cover = hide->scene().defs.at("Cover");
  const auto lamp = hide->scene().defs.at("Viewing");
  auto &ctx = hide->context();
  ctx.observe(lamp.get(), "on", [&](const auto &event) {
    transitions.push_back(event.time);
    std::cout << event.time << " s, lamp "
              << (std::any_cast<bool>(event.value) ? "on" : "off") << '\n';
  });
  hide->tick(0);
  hide->tick(1);
  // A start command alone is accepted into the queue, then ignored.
  if (ctx.postEvent(cover.get(), "set_startTime", 3.) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  hide->tick(3);
  if (sdk::readField<double>(*cover, "startTime").value() != 1)
    return 1;

  // Re-arm in place with an ordered pair at the new arrival time.
  if (ctx.postEvent(cover.get(), "set_stopTime", 6.) !=
          sdk::FieldWriteResult::Ok ||
      ctx.postEvent(cover.get(), "set_startTime", 6.) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  for (int second = 6; second <= 14; ++second) {
    hide->tick(second);
    // The clock samples before queued input. New elapsed time appears one tick
    // later.
    std::cout << second << " s, elapsed "
              << sdk::readField<double>(*cover, "elapsedTime").value()
              << " s\n";
    if (sdk::readField<bool>(*lamp, "on").value() != (second == 14) ||
        sdk::readField<double>(*cover, "elapsedTime").value() !=
            (second == 6 ? 5 : second - 6))
      return 1;
  }
  if (transitions != std::vector<double>{1., 14.})
    return 1;
  std::cout << transitions.back() - transitions.front()
            << " s of continuous darkness\n";
}
