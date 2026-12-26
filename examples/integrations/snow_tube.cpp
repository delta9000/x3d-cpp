// Decide when to hold the final frame of a snow tube sliding uphill.
#include "DisMath.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <variant>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() {
  constexpr auto slope = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Tube" networkMode="networkWriter" deadReckoning="5"
      translation="0 2 -6" linearVelocity="0 3 -4" linearAcceleration="0 -1.5 2">
      <MetadataInteger DEF="Clock" containerField="metadata" name="fps" reference="urn:tube:edit" value="24"/>
    </EspduTransform>
  </Scene></X3D>)";
  auto log = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = log;
  auto cut = sdk::RuntimeSession::create(
      sdk::parseDocument(slope, sdk::Encoding::XML), options);
  cut->tick(0);
  const auto &start = std::get<dis::EntityStatePdu>(log->sent({}).at(1).body);
  const int fps = sdk::readField<x3d::core::MFInt32>(
                      *cut->scene().defs.at("Clock"), "value")
                      .value()
                      .at(0);
  // The acceleration opposes the velocity on both axes of this ramp.
  if (fps <= 0 || start.linearAcceleration.z >= 0)
    return 1;
  const double stop = -start.linearVelocity.z / start.linearAcceleration.z;
  const auto at = [&](int frame) {
    return dis::deadReckon(start, std::min(frame / double(fps), stop)).location;
  };
  const auto crest = at(48), late = at(72);
  const auto uncapped = dis::deadReckon(start, 3).location;
  std::cout << "Freeze at frame " << stop * fps << ", height " << crest.z
            << " m, north " << crest.y << " m. Untrimmed height " << uncapped.z
            << " m\n";
  return stop * fps != 48 || crest.z != 5 || crest.y != 10 ||
         at(24).z != 4.25 || late != crest || uncapped.z != 4.25;
}
