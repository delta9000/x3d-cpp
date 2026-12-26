// Separate key impacts from periodic carriage noise in a teleprinter
// recording. The second track contains only the reference noise.
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <Gain DEF="Sum" description="Telex carriage" channelInterpretation="DISCRETE">
   <MetadataFloat containerField="metadata" name="strike" reference="urn:telex:full-scale" value=".375"/>
   <BufferAudioSource loop="true" numberOfChannels="1" sampleRate="8000" buffer=".25 -.25 .75 -.25 .25 .25"/>
   <Gain DEF="Null" enabled="false" gain="-1" tailTime="0">
    <BufferAudioSource loop="true" numberOfChannels="1" sampleRate="8000" buffer=".25 -.25 .25 -.25 .25 -.25"/>
   </Gain>
  </Gain>
 </AudioDestination>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &sum =
      dynamic_cast<x3d::nodes::Gain &>(*session->scene().defs.at("Sum"));
  auto &ref = dynamic_cast<x3d::nodes::Gain &>(*sum.getChildren().at(1));
  auto &track = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *sum.getChildren().at(0));
  auto &noise = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *ref.getChildren().at(0));
  auto limit =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*sum.getMetadata())
          .getValue()
          .at(0);
  // The host sums signals using the processor bypass rule for a disabled Gain.
  auto strikes = [&] {
    int count = 0;
    for (std::size_t i = 0; i < track.getBuffer().size(); ++i) {
      double level =
          track.getBuffer()[i] +
          (ref.getEnabled() ? ref.getGain() : 1) * noise.getBuffer().at(i);
      count += std::abs(level) >= limit;
    }
    return count;
  };
  session->tick(0);
  int bypass = strikes();
  if (ref.getIsActive() ||
      session->context().writeField(&ref, "enabled", true) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(.25);
  int isolated = strikes();
  if (!ref.getIsActive() || session->context().writeField(&ref, "gain", 0.f) !=
                                sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(.5);
  std::cout << sum.X3DTimeDependentNode::getDescription() << ", " << bypass
            << " peaks bypassed, " << isolated << " isolated strikes, "
            << strikes() << " peak with reference muted\n";
  return bypass == 5 && isolated == 2 && strikes() == 1 ? 0 : 1;
}
