// Matched embossing dies produce opposite signed pulses. Trace both
// splitter taps to a shared summing node and test for a residual.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <ChannelSplitter description="Embossing dies" enabled="true" channelCountMode="EXPLICIT"
     channelInterpretation="DISCRETE" gain=".25">
   <MetadataFloat containerField="metadata" name="tolerance" reference="urn:dies:level" value=".02"/>
   <BufferAudioSource numberOfChannels="2" sampleRate="8000" buffer=".75 -.75"/>
   <Gain DEF="Sum" containerField="outputs"/>
   <Gain USE="Sum" containerField="outputs"/>
  </ChannelSplitter>
  <AudioDestination><Gain USE="Sum"/></AudioDestination>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &dies =
      dynamic_cast<x3d::nodes::ChannelSplitter &>(*doc.scene.rootNodes.at(0));
  float tolerance =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*dies.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto graph = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem sound(graph);
  for (auto &root : doc.scene.rootNodes)
    sound.attach(root.get(), ctx);
  std::map<audio::NodeHandle, int> taps;
  audio::NodeHandle sum = audio::kInvalidNodeHandle;
  x3d::core::MFFloat sample;
  for (auto &op : graph->creates) {
    if (op.kind == audio::NodeKind::ChannelSelector)
      taps[op.handle] = op.params.channelSelection;
    if (op.kind == audio::NodeKind::Gain)
      sum = op.handle;
    if (op.kind == audio::NodeKind::Buffer)
      sample = op.params.samples;
  }
  if (!dies.getEnabled() ||
      dies.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::EXPLICIT ||
      dies.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE ||
      taps.size() != 2)
    return 1;
  auto residual = [&]() {
    float level = 0;
    int paths = 0;
    for (const auto &edge : graph->connects)
      if (edge.dst == sum) {
        ++paths;
        level += sample.at(taps.at(edge.src)) * dies.getGain();
      }
    std::cout << dies.getDescription() << ", " << paths << " paths, residual "
              << level << " full scale\n";
    return paths == 2 ? std::abs(level) : -1.f;
  };
  if (residual() != 0)
    return 1;
  sample.at(1) = -.5f;
  float level = residual();
  return level == .0625f && level > tolerance ? 0 : 1;
}
