// Reserve silence at the head of a Foley take. The scratch track only
// needs the first block, so retire it during the second master callback.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <map>
#include <memory>
#include <string>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <StreamAudioDestination DEF="Take" description="Gravel" streamIdentifier='"master"'
   enabled="true" channelCountMode="EXPLICIT" channelInterpretation="DISCRETE">
    <MetadataInteger containerField="metadata" name="preroll" reference="urn:foley:frames" value="960"/>
  </StreamAudioDestination>
  <StreamAudioDestination DEF="Slate" streamIdentifier='"scratch"'/>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &take = dynamic_cast<x3d::nodes::StreamAudioDestination &>(
      *doc.scene.defs.at("Take"));
  int preroll =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*take.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  for (auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);
  const auto &mix = graph->creates.at(0).params;
  if (!mix.enabled ||
      mix.channelCountMode != audio::ChannelCountMode::Explicit ||
      mix.channelInterpretation != audio::ChannelInterpretation::Discrete)
    return 1;
  std::map<std::string, int> frames;
  sound->setAudioOutputSink([&](const audio::AudioStreamOutput &block) {
    auto &total = frames[block.streamIdentifier->at(0)];
    total += block.frames;
    if (block.node == &take && total == preroll)
      sound->detach(doc.scene.defs.at("Slate").get(), ctx);
  });
  ctx.tick(0);
  for (int i = 1; i <= 3; ++i) {
    sound->renderStreams(480, 48000, 2);
    ctx.tick(i * .01);
  }
  std::cout << take.getDescription() << ", master " << frames["master"] / 48
            << " ms, scratch " << frames["scratch"] / 48 << " ms\n";
  return frames["master"] == 1440 && frames["scratch"] == 480 &&
                 sound->streamDestinationCount() == 1
             ? 0
             : 1;
}
