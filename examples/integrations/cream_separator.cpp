// Predict rotor turns on a simulated dairy separator. Each tooth passing
// the pickup advances the tachometer by 1/12 revolution.
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto rig = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<AudioDestination><OscillatorSource DEF="Pickup" enabled="false" description="Cream bowl"
  frequency="600" detune="1200" startTime="1" pauseTime="2" resumeTime=".5" stopTime="4">
 <MetadataInteger containerField="metadata" name="teeth" reference="urn:separator:pulses-per-rev" value="12"/>
</OscillatorSource></AudioDestination></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &pickup = dynamic_cast<x3d::nodes::OscillatorSource &>(
      *rig->scene().defs.at("Pickup"));
  const int teeth =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*pickup.getMetadata())
          .getValue()
          .at(0);
  auto &ctx = rig->context();
  rig->tick(0);
  if (pickup.getEnabled() ||
      ctx.writeField(&pickup, "enabled", true) != sdk::FieldWriteResult::Ok)
    return 1;
  rig->tick(1);
  rig->tick(2.25);
  if (!pickup.getIsPaused() || pickup.getPauseTime() != 2.25)
    return 1;
  if (ctx.writeField(&pickup, "resumeTime", 3.0) != sdk::FieldWriteResult::Ok)
    return 1;
  rig->tick(3);
  if (!pickup.getIsActive() || pickup.getIsPaused() || teeth <= 0)
    return 1;
  rig->tick(4.5);
  const double rps =
      pickup.getFrequency() * std::exp2(pickup.getDetune() / 1200.) / teeth;
  const double turns = rps * pickup.getElapsedTime();
  std::cout << pickup.X3DTimeDependentNode::getDescription() << ", " << rps * 60
            << " rpm, " << turns << " turns\n";
  return !pickup.getIsActive() && rps == 100 && turns == 225 ? 0 : 1;
}
