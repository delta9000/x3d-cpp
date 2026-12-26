// One independent narration lane seats three visitors. Dry-run a pod
// opening and a later loss of output capacity with silent blocks.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <vector>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <AudioDestination description="Story pods" enabled="false" maxChannelCount="4"
      channelCountMode="CLAMPED_MAX" channelInterpretation="DISCRETE">
    <MetadataInteger containerField="metadata" name="seats" reference="urn:pods:per-lane" value="3"/>
    <BufferAudioSource numberOfChannels="4" sampleRate="8000" buffer="0 0 0 0" loop="true"/>
  </AudioDestination>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &bank =
      dynamic_cast<x3d::nodes::AudioDestination &>(*doc.scene.rootNodes.at(0));
  int seats =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*bank.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  sound->attach(&bank, ctx);
  ctx.addSystem(sound);
  const auto &config = graph->creates.at(0).params;
  if (config.channelCountMode != audio::ChannelCountMode::ClampedMax ||
      config.channelInterpretation != audio::ChannelInterpretation::Discrete ||
      config.maxChannelCount != 4)
    return 1;
  ctx.tick(0);
  auto occupancy = [&](int second) {
    std::vector<float> block;
    sound->renderChannels(8, 8000, 4, block);
    ctx.tick(second);
    if (block.size() != 32)
      return -1;
    int capacity =
        bank.getIsActive() ? seats * std::min(4, bank.getMaxChannelCount()) : 0;
    std::cout << bank.getDescription() << " at " << second << " s, " << capacity
              << " seats\n";
    return capacity;
  };
  if (occupancy(1) != 0)
    return 1;
  bank.setEnabled(true);
  ctx.tick(1.5);
  if (occupancy(2) != 12)
    return 1;
  bank.setMaxChannelCount(0);
  ctx.tick(2.5);
  return occupancy(3) == 0 && !bank.getIsActive() ? 0 : 1;
}
