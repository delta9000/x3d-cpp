// Count net cord payout on a model balloon winch. The two planes carry
// quadrature encoder signals, including a reversal and a repeated state.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <string>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<AudioDestination><BufferAudioSource DEF="Spool" description="Balloon tether"
   numberOfChannels="2" sampleRate="8000" bufferDuration=".0005"
   channelInterpretation="DISCRETE" channelCountMode="EXPLICIT"
   buffer="-1 1 1 -1 -1 -1 1 1   -1 -1 1 1 -1 1 1 1">
 <MetadataFloat containerField="metadata" name="advance" reference="urn:winch:mm-per-edge" value=".25"/>
</BufferAudioSource></AudioDestination></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &spool = dynamic_cast<x3d::nodes::BufferAudioSource &>(
      *doc.scene.defs.at("Spool"));
  if (spool.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::EXPLICIT ||
      spool.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE ||
      spool.getBufferDuration() != .0005)
    return 1;
  auto advance =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*spool.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto graph = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem sound(graph);
  sound.attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.process();
  const auto &pcm = graph->creates.back().params;
  const int n = spool.getBufferLength();
  if (pcm.sampleChannels != 2 || n != 8 || spool.getBufferDuration() != .001)
    return 1;
  const auto &s = pcm.samples;
  float mm = 0;
  for (int i = 1; i < n; ++i) {
    // Signed area of successive quadrature states is +/-2 per edge.
    mm += advance * (s.at(i - 1) * s.at(n + i) - s.at(n + i - 1) * s.at(i)) / 2;
    if (i == 4 && mm != 1)
      return 1;
  }
  std::cout << sdk::readField<std::string>(spool, "description").value() << ", "
            << mm << " mm net in " << spool.getBufferDuration() * 1000
            << " ms\n";
  return mm == .5 ? 0 : 1;
}
