// Reconcile two olive counters after a polling gap. A complete stroke clears
// all six lanes. A tray removed halfway through a stroke gets no partial
// credit.
#include "x3d/sdk.hpp"

#include <any>
#include <cstdint>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  int pulses = 0, reported = 0;
  double delivered = 0;
  auto line = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <TimeSensor DEF="Stroke" cycleInterval=".25" loop="true" stopTime="3.125"/>
      <IntegerTrigger DEF="Lanes" integerKey="6"/>
      <ROUTE fromNode="Stroke" fromField="cycleComplete" toNode="Lanes" toField="set_boolean"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto stroke = line->scene().defs.at("Stroke");
  const auto lanes = line->scene().defs.at("Lanes");
  line->context().observe(lanes.get(), "triggerValue", [&](const auto &event) {
    ++pulses;
    reported += std::any_cast<std::int32_t>(event.value);
    delivered = event.time;
  });

  int packed = 0, prior = 0;
  for (double now : {0., .25, .5, 2.875, 4., 5.}) {
    line->tick(now);
    const auto total =
        sdk::readField<std::int32_t>(*stroke, "cycleCount").value();
    packed += 6 * (total - prior);
    prior = total;
    std::cout << now << " s, pulse counter " << reported << ", tray " << packed
              << " olives\n";
    if (now == 2.875 && (packed != 66 || reported != 18))
      return 1;
  }
  const double last =
      sdk::readField<double>(*stroke, "cycleCompleteTime").value();
  std::cout << "Last full stroke at " << last << " s, reported at " << delivered
            << " s\n";
  return !(pulses == 4 && reported == 24 && packed == 72 && last == 3 &&
           delivered == 4 &&
           !sdk::readField<bool>(*stroke, "isActive").value() &&
           sdk::readField<float>(*stroke, "fraction_changed").value() == .5f);
}
