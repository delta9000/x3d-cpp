// Certify a wax cylinder transfer preset against a DC offset plus a
// Nyquist pilot. The two limiting gains of a low shelf are exact.
#include "x3d/nodes/BiquadFilter.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <BiquadFilter DEF="Shelf" type="LOWSHELF" description="Cylinder pickup"
    gain="-12.0412" frequency="125" enabled="true" tailTime=".032"
    channelCountMode="CLAMPED_MAX" channelInterpretation="DISCRETE"
    startTime="1" pauseTime="2" resumeTime="3" stopTime="4">
   <MetadataFloat containerField="metadata" name="maxBias" reference="urn:transfer:full-scale" value=".15"/>
   <BufferAudioSource loop="true" startTime="1" sampleRate="8000" numberOfChannels="1" buffer=".75 .25 .75 .25"/>
  </BiquadFilter>
 </AudioDestination></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &eq = dynamic_cast<x3d::nodes::BiquadFilter &>(
      *session->scene().defs.at("Shelf"));
  auto &probe = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *eq.getChildren().at(0));
  auto limit =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*eq.getMetadata())
          .getValue()
          .at(0);
  if (eq.getType() != x3d::core::BiquadTypeFilterChoices::LOWSHELF ||
      eq.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::CLAMPED_MAX ||
      eq.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE)
    return 1;
  double bias = 0, pilot = 0;
  for (int i = 0; i < int(probe.getBuffer().size()); ++i) {
    double v = probe.getBuffer()[i] / double(probe.getBuffer().size());
    bias += v;
    pilot += (i % 2) ? -v : v;
  }
  session->tick(1);
  session->tick(2);
  // A newer resumeTime supersedes the pause, so no clock time is lost.
  if (!eq.getIsActive() || eq.getIsPaused() || !eq.getEnabled())
    return 1;
  const double corrected = bias * std::pow(10., eq.getGain() / 20.);
  session->tick(4);
  const double cycles = eq.getFrequency() * eq.getTailTime();
  std::cout << eq.X3DTimeDependentNode::getDescription() << ", bias " << bias
            << " to " << corrected << " FS, pilot " << pilot << " FS, "
            << cycles << " cutoff cycles in tail\n";
  return bias > limit && corrected < limit &&
                 std::abs(corrected - .125) < 1e-6 && pilot == .25 &&
                 cycles == 4 && eq.getElapsedTime() == 3
             ? 0
             : 1;
}
