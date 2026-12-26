// Replay a feeder current meter on a substation display. Raise an alarm
// after two continuous seconds at or above 400 A. Clear it immediately
// below that level. Assume each sample holds until the next reading.
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  // One interval per state. An extra key at full scale (500 A) would
  // trigger a new timestamp there, even if its value were also true.
  // TimeTrigger records both rising and falling edges.
  constexpr auto panel = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <BooleanSequencer DEF="High" key="0 0.8" keyValue="false true"/>
    <TimeTrigger DEF="Edge"/>
    <ROUTE fromNode="High" fromField="value_changed" toNode="Edge" toField="set_boolean"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(panel, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto high = session->scene().defs.at("High");
  const auto edge = session->scene().defs.at("Edge");

  // set_fraction is SFFloat. Verify a host sending a double gets a diagnostic.
  if (ctx.postEvent(high.get(), "set_fraction", 0.8) !=
      sdk::FieldWriteResult::TypeMismatch)
    throw std::runtime_error("expected a type error for double input");

  std::cout << "seconds,amperes,high_seconds,display\n";
  const auto sample = [&](double now, int amperes, double lastEdge,
                          bool expectedAlarm) {
    const auto result = ctx.postEvent(high.get(), "set_fraction",
                                      static_cast<float>(amperes) / 500.f);
    if (result != sdk::FieldWriteResult::Ok)
      throw std::runtime_error(std::string("meter input rejected: ") +
                               sdk::fieldWriteResultName(result));
    session->tick(now);
    const bool over = sdk::readField<bool>(*high, "value_changed").value();
    const double since = sdk::readField<double>(*edge, "triggerTime").value();
    const double duration = over ? now - since : 0;
    const bool alarm = duration >= 2;
    std::cout << now << ',' << amperes << ',' << duration << ','
              << (alarm  ? "alarm"
                  : over ? "pending"
                         : "normal")
              << '\n';
    if (over != (amperes >= 400) || since != lastEdge || alarm != expectedAlarm)
      throw std::runtime_error("unexpected alarm state or edge time at " +
                               std::to_string(now) + " s");
  };

  sample(0, 380, 0, false);
  sample(1, 430, 1, false);
  sample(2.75, 399, 2.75, false); // Short surge clears.
  sample(4, 400, 4, false);       // Exactly on the threshold.
  sample(5.5, 450, 4, false);
  sample(5.75, 500, 4, false); // Full scale during the same overload.
  sample(6, 450, 4, true);
  sample(7, 400, 4, true);
  sample(7.25, 399, 7.25, false);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Substation alarm: " << error.what() << '\n';
  return 1;
}
