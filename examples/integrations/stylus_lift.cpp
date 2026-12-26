// Reconstruct when a virtual engraving stylus crosses a lift threshold
// between two samples. The host inspects each oversampled substep.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/WaveShaper.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <WaveShaper DEF="Tip" description="Sapphire stylus" curve="0 0 1" oversample="4X" enabled="true"
    channelCountMode="EXPLICIT" channelInterpretation="DISCRETE"
    startTime="1" pauseTime="2" resumeTime=".5" stopTime="3" tailTime=".000125">
   <MetadataFloat containerField="metadata" name="lift" reference="urn:stylus:fraction" value=".4"/>
   <BufferAudioSource startTime="1" numberOfChannels="1" sampleRate="8000" buffer="-1 1"/>
  </WaveShaper>
 </AudioDestination></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &tip = dynamic_cast<x3d::nodes::WaveShaper &>(*doc.scene.defs.at("Tip"));
  auto lift =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*tip.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto log = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem sound(log);
  sound.attach(doc.scene.rootNodes.at(0).get(), ctx);
  audio::NodeParams shaper, drive;
  for (const auto &node : log->creates) {
    if (node.kind == audio::NodeKind::WaveShaper)
      shaper = node.params;
    if (node.kind == audio::NodeKind::Buffer)
      drive = node.params;
  }
  if (!shaper.enabled ||
      shaper.channelCountMode != audio::ChannelCountMode::Explicit ||
      shaper.channelInterpretation != audio::ChannelInterpretation::Discrete ||
      shaper.oversample != 4)
    return 1;
  ctx.tick(1);
  if (!tip.getIsActive())
    return 1;
  int step = 0;
  for (; step <= shaper.oversample; ++step) {
    double pos = 1 + std::lerp(drive.samples.at(0), drive.samples.at(1),
                               double(step) / shaper.oversample);
    int i = pos < 1 ? 0 : 1;
    if (std::lerp(shaper.curve.at(i), shaper.curve.at(i + 1), pos - i) >= lift)
      break;
  }
  double microseconds = 1e6 * step / (shaper.oversample * drive.sampleRate);
  ctx.tick(2);
  if (!tip.getIsPaused())
    return 1;
  ctx.tick(3);
  std::cout << tip.X3DTimeDependentNode::getDescription() << ", lift after "
            << microseconds << " us, tail "
            << shaper.tailTime * drive.sampleRate << " frame\n";
  return microseconds == 93.75 &&
                 std::lround(shaper.tailTime * drive.sampleRate) == 1 &&
                 !tip.getIsPaused() && !tip.getIsActive()
             ? 0
             : 1;
}
