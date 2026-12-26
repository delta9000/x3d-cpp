// Rehearse a prism scan with two detector bands, blue through 550 nm and
// red above it. Test a live reversal against a reversal at band crossover.
#include "x3d/sdk.hpp"

#include <cstdint>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto scan = [](double flip, float expectedJump) {
    auto rig = sdk::RuntimeSession::create(sdk::parseDocument(
        R"(<X3D profile="Full" version="4.1"><Scene>
        <TimeSensor DEF="Sweep" cycleInterval="4" reverse="false"/>
        <ScalarInterpolator DEF="Nm" key="0 1" keyValue="400 700"/>
        <IntegerSequencer DEF="Band" key="0 .5 .5" keyValue="1 1 2"/>
        <ROUTE fromNode="Sweep" fromField="fraction_changed" toNode="Nm" toField="set_fraction"/>
        <ROUTE fromNode="Sweep" fromField="fraction_changed" toNode="Band" toField="set_fraction"/>
      </Scene></X3D>)",
        sdk::Encoding::XML));
    const auto &defs = rig->scene().defs;
    const auto drive = defs.at("Sweep");
    auto wavelength = [&] {
      return sdk::readField<float>(*defs.at("Nm"), "value_changed").value();
    };
    rig->tick(0);
    rig->tick(flip);
    const float before = wavelength();
    if (rig->context().writeField(drive.get(), "reverse", true) !=
        sdk::FieldWriteResult::Ok)
      return false;
    // Resample without advancing time to isolate the change of direction.
    rig->tick(flip);
    const float jump = wavelength() - before;
    std::cout << "Reversal at " << flip << " s, " << before << " to "
              << wavelength() << " nm, jump " << jump << " nm\n";
    for (double t = flip; t <= 4; t += .25) {
      rig->tick(t);
      const auto band =
          sdk::readField<std::int32_t>(*defs.at("Band"), "value_changed")
              .value();
      if (wavelength() != 700 - 75 * t || band != (wavelength() <= 550 ? 1 : 2))
        return false;
    }
    return jump == expectedJump &&
           !sdk::readField<bool>(*drive, "isActive").value() &&
           sdk::readField<double>(*drive, "cycleCompleteTime").value() == 4;
  };
  return !(scan(1, 150) && scan(2, 0));
}
