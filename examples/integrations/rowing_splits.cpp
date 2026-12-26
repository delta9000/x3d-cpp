// Time 500 m sectors from an F1 button beside a rowing ergometer.
#include "x3d/sdk.hpp"
#include <any>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;
int main() {
  auto timer = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <KeySensor DEF="Mat" enabled="false" description="F1 marks a 500 m split"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto mat = timer->scene().defs.at("Mat");
  auto &ctx = timer->context();
  std::vector<double> marks;
  bool held = false;
  const auto down =
      ctx.observe(mat.get(), "actionKeyPress", [&](const auto &event) {
        if (std::any_cast<std::int32_t>(event.value) == 1 && !held) {
          held = true;
          marks.push_back(event.time);
        }
      });
  const auto up =
      ctx.observe(mat.get(), "actionKeyRelease", [&](const auto &event) {
        if (std::any_cast<std::int32_t>(event.value) == 1)
          held = false;
      });
  const auto press = [&](double t, bool state) {
    ctx.keys().pushActionKey(1, state);
    timer->tick(t);
  };
  press(0, true);
  press(0.2, false); // Rehearsal while disarmed.
  if (!marks.empty() || !ctx.keys().events.empty())
    return 1;
  if (ctx.postEvent(mat.get(), "set_enabled", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  press(1, true);
  // Releasing Shift changes isActive while F1 is still held.
  ctx.keys().pushModifierKey(1, true);
  timer->tick(1.1);
  ctx.keys().pushModifierKey(1, false);
  timer->tick(1.2);
  if (sdk::readField<bool>(*mat, "isActive") != false || !held)
    return 3;
  press(1.3, true); // OS repeat
  press(1.4, false);
  press(103, true);
  press(103.2, false);
  press(201, true);
  press(201.1, false);
  ctx.removeListener(down);
  ctx.removeListener(up);
  if (held || marks.size() != 3)
    return 4;
  double first = marks[1] - marks[0], second = marks[2] - marks[1];
  const double speed = 1000 / (first + second);
  std::cout << "500 m splits " << first << " and " << second << " s, average "
            << speed << " m/s\n";
  return first != 102 || second != 98 || std::abs(speed - 5) > 1e-6;
}
