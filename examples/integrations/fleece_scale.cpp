// Tare the animated dial of a wool scale. With this time constant the
// needle covers half of its remaining travel each second.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto scale = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <ScalarDamper DEF="Needle" order="1" tau="1.442695041" tolerance=".0001"
        initialValue="0" initialDestination=".5"/>
      <ScalarInterpolator DEF="Dial" key="0 1" keyValue="0 16"/>
      <ROUTE fromNode="Needle" fromField="value_changed" toNode="Dial" toField="set_fraction"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &ctx = scale->context();
  const auto needle = scale->scene().defs.at("Needle"),
             dial = scale->scene().defs.at("Dial");
  auto weigh = [&](double t, float expected, bool moving) {
    scale->tick(t);
    const auto kg = sdk::readField<float>(*dial, "value_changed").value();
    const auto active = sdk::readField<bool>(*needle, "isActive").value();
    std::cout << t << " s, " << kg << " kg, " << (active ? "moving" : "idle")
              << '\n';
    return std::abs(kg - expected) < .0001f && active == moving;
  };
  auto zero = [&](const char *field) {
    return ctx.postEvent(needle.get(), field, 0.f) == sdk::FieldWriteResult::Ok;
  };
  // Reset only the display of the eight kilogram basket. A second tick at
  // the same instant holds zero. A later tick starts chasing the old mass.
  if (!weigh(0, 0, true) || !weigh(1, 4, true) || !zero("set_value") ||
      !weigh(2, 0, false) || !weigh(2, 0, false) || !weigh(3, 4, true))
    return 1;
  // Set the net load to zero before moving the dial back to its origin.
  return !(zero("set_destination") && zero("set_value") && weigh(4, 0, false) &&
           weigh(5, 0, false) && weigh(20, 0, false));
}
