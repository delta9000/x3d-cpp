// Match impacts from tracer beads between two flume pickups. An offline
// host delays the upstream peak list and compensates for downstream loss.
#include "x3d/nodes/Delay.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <Delay DEF="Transit" description="Flume B" gain=".5" enabled="true" channelCountMode="EXPLICIT"
   channelInterpretation="DISCRETE" delayTime=".125" maxDelayTime=".25"
   startTime="1" pauseTime="2" resumeTime=".5" stopTime="5">
   <MetadataDouble containerField="metadata" name="spacing" reference="urn:flume:metres" value=".375"/>
  </Delay>
 </AudioDestination></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &lag =
      dynamic_cast<x3d::nodes::Delay &>(*session->scene().defs.at("Transit"));
  auto &ctx = session->context();
  const double spacing =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*lag.getMetadata())
          .getValue()
          .at(0);
  if (lag.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::EXPLICIT ||
      lag.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE)
    return 1;
  struct Peak {
    double t, level;
  };
  constexpr Peak downstream[] = {
      {1.125, .5}, {1.25, .25}, {2.125, .5}, {3.125, .125}, {5.125, .5}};
  int matches = 0;
  for (Peak bead :
       std::array<Peak, 5>{{{1, 1}, {1.125, .5}, {2, 1}, {3, .25}, {5, 1}}}) {
    if (bead.t == 3 &&
        ctx.writeField(&lag, "resumeTime", 3.) != sdk::FieldWriteResult::Ok)
      return 1;
    session->tick(bead.t);
    if (!lag.getEnabled() || !lag.getIsActive() || lag.getIsPaused())
      continue;
    for (auto hit : downstream)
      if (hit.t == bead.t + lag.getDelayTime() &&
          hit.level == bead.level * lag.getGain())
        ++matches;
  }
  const double speed = spacing / lag.getDelayTime();
  // A slower-flow estimate can exceed the ring buffer's capacity.
  auto status = ctx.writeField(&lag, "delayTime", spacing / 1.);
  std::cout << lag.X3DTimeDependentNode::getDescription() << ", " << matches
            << " matches at " << speed << " m/s, slow run needs "
            << lag.getDelayTime() - lag.getMaxDelayTime()
            << " s more storage\n";
  return matches == 3 && speed == 3 && status == sdk::FieldWriteResult::Ok &&
                 lag.getDelayTime() > lag.getMaxDelayTime()
             ? 0
             : 1;
}
