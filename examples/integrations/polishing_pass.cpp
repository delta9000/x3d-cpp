// Register an abrasive belt's synthetic three-lane noise trace against
// travel. Compare a preloaded resume with a resume issued during a pause.
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  auto run = [](bool defer) {
    auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <StreamAudioSource DEF="Belt" description="Edge finish" streamIdentifier='"abrasive"'
    enabled="true" gain=".25" startTime="2" pauseTime="3" resumeTime="5" stopTime="6"
    channelCountMode="CLAMPED_MAX" channelInterpretation="DISCRETE">
   <MetadataDouble containerField="metadata" name="feed" reference="urn:belt:mm-per-s" value="125"/>
  </StreamAudioSource>
 </AudioDestination>
</Scene></X3D>)",
                                  sdk::Encoding::XML);
    auto &belt = dynamic_cast<x3d::nodes::StreamAudioSource &>(
        *doc.scene.defs.at("Belt"));
    double feed =
        dynamic_cast<const x3d::nodes::MetadataDouble &>(*belt.getMetadata())
            .getValue()
            .at(0);
    sdk::X3DExecutionContext ctx;
    ctx.buildSceneGraph(doc.scene);
    sdk::attachStandardRuntime(doc.scene, ctx);
    double resume = belt.getResumeTime();
    if (defer)
      belt.setResumeTime(0);
    double fault = -1;
    for (int t = 0; t <= 6; ++t) {
      if (defer && t == 4)
        belt.setResumeTime(resume);
      ctx.tick(t);
      if (!belt.getIsActive() || belt.getIsPaused())
        continue;
      // On the host, keep the first two channels and inspect the right edge.
      if (belt.getChannelCountMode() !=
              x3d::core::ChannelCountModeChoices::CLAMPED_MAX ||
          belt.getChannelInterpretation() !=
              x3d::core::ChannelInterpretationChoices::DISCRETE)
        break;
      const float lanes[] = {.2f, t == 5 ? 1.f : .4f, 1.f};
      if (lanes[1] * belt.getGain() > .2f)
        fault = feed * belt.getElapsedTime();
    }
    double length = feed * belt.getElapsedTime();
    std::cout << belt.X3DTimeDependentNode::getDescription() << " flaw at "
              << fault << " of " << length << " mm\n";
    return std::pair{fault, length};
  };
  return run(false) == std::pair{375., 500.} &&
                 run(true) == std::pair{125., 250.}
             ? 0
             : 1;
}
