// Replay one pair of peak readings per second. Only the entrance lane
// counts toward attendance. Hold the counter during a mechanical reset.
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <AudioDestination>
    <Gain DEF="Gate" description="West turnstile" enabled="true" gain=".5"
      channelCountMode="EXPLICIT" channelInterpretation="DISCRETE"
      startTime="1" pauseTime="3" resumeTime=".5" stopTime="7" tailTime="0">
     <MetadataFloat containerField="metadata" name="clickThreshold" reference="urn:turnstile:peak" value=".3"/>
    </Gain>
   </AudioDestination>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &gate =
      dynamic_cast<x3d::nodes::Gain &>(*session->scene().defs.at("Gate"));
  const auto &limit =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*gate.getMetadata());
  if (gate.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::EXPLICIT ||
      gate.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE ||
      session->context().writeField(&gate, "tailTime", .2) !=
          sdk::FieldWriteResult::Filtered ||
      gate.getTailTime() != 0)
    return 1;

  struct Packet {
    float entrance, exit;
  };
  constexpr Packet clicks[] = {{1, 0},   {.6f, 0}, {.5f, 1}, {1, 1},
                               {.8f, 0}, {0, .8f}, {1, 1},   {1, 0}};
  std::array<int, 2> tally{};
  for (int second = 0; second < 8; ++second) {
    if (second == 4 && session->context().writeField(&gate, "resumeTime", 4.) !=
                           sdk::FieldWriteResult::Ok)
      return 1;
    session->tick(second);
    if (!gate.getEnabled() || !gate.getIsActive() || gate.getIsPaused())
      continue;
    tally[0] +=
        clicks[second].entrance * gate.getGain() >= limit.getValue().at(0);
    tally[1] += clicks[second].exit * gate.getGain() >= limit.getValue().at(0);
  }
  std::cout << sdk::readField<std::string>(gate, "description").value() << ", "
            << tally[0] << " entries and " << tally[1] << " exits in "
            << gate.getElapsedTime() << " s\n";
  return tally == std::array{3, 3} && gate.getElapsedTime() == 5 &&
                 !gate.getIsActive()
             ? 0
             : 1;
}
