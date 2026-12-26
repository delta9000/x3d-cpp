// A mineral exhibit advances through three specimen trays every two seconds.
// A pause spanning a tray change separates its due time from display time.
#include "x3d/sdk.hpp"

#include <cstdint>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  std::vector<double> shown;
  auto hall = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
        <TimeSensor DEF="Motor" cycleInterval="2" loop="true" pauseTime="4.25"/>
        <IntegerSequencer DEF="Tray" key="0 .3 .7" keyValue="17 23 42"/>
        <ROUTE fromNode="Motor" fromField="cycleComplete" toNode="Tray" toField="next"/>
      </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &ctx = hall->context();
  const auto clock = hall->scene().defs.at("Motor"),
             tray = hall->scene().defs.at("Tray");
  ctx.observe(tray.get(), "value_changed",
              [&](const auto &event) { shown.push_back(event.time); });
  auto inspect = [&](double now, int id, bool held, double expectedDue) {
    hall->tick(now);
    auto specimen =
        sdk::readField<std::int32_t>(*tray, "value_changed").value();
    auto due = sdk::readField<double>(*clock, "cycleCompleteTime").value();
    std::cout << now << " s, specimen " << specimen << ", due " << due
              << " s\n";
    return specimen == id && due == expectedDue &&
           sdk::readField<bool>(*clock, "isPaused").value() == held;
  };

  if (ctx.postEvent(tray.get(), "set_fraction", 0.f) !=
          sdk::FieldWriteResult::Ok ||
      !inspect(0, 17, false, -1) || !inspect(2, 23, false, 2) ||
      !inspect(4.5, 23, true, 2))
    return 1;
  // The pause time is stamped by the tick that actually suspended the motor.
  const auto paused = sdk::readField<double>(*clock, "pauseTime").value();
  if (paused != 4.5 ||
      ctx.writeField(clock.get(), "resumeTime", paused) !=
          sdk::FieldWriteResult::Ok ||
      !inspect(6, 23, true, 2))
    return 1;
  if (ctx.writeField(clock.get(), "resumeTime", 6.5) !=
          sdk::FieldWriteResult::Ok ||
      !inspect(6.5, 42, false, 4) || !inspect(8, 17, false, 8) ||
      shown != std::vector<double>{0., 2., 6.5, 8.})
    return 1;
  std::cout << "Tray 42 displayed " << shown[2] - 4 << " s late\n";
}
