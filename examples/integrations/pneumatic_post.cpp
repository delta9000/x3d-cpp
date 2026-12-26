// Count complete capsule pressure pulses in a synthetic pneumatic mail
// station. Run a first difference over one burst, including the filter tail.
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <Convolver DEF="Port" description="Returns tube" gain=".5" buffer="1 -1" normalize="false"
    channelCountMode="CLAMPED_MAX" channelInterpretation="DISCRETE" enabled="true"
    startTime=".001" pauseTime=".00125" resumeTime=".0015" stopTime=".002" tailTime=".000125">
   <MetadataDouble containerField="metadata" name="edge" reference="urn:mail:threshold" value=".25"/>
   <BufferAudioSource startTime=".001" numberOfChannels="1" sampleRate="8000" buffer="0 .5 .5 0 .125 0 1 1"/>
  </Convolver>
 </AudioDestination>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &port =
      dynamic_cast<x3d::nodes::Convolver &>(*session->scene().defs.at("Port"));
  const auto &air = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *port.getChildren().at(0));
  const double limit =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*port.getMetadata())
          .getValue()
          .at(0);
  if (port.bufferNormalization() || !port.getEnabled() ||
      port.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::CLAMPED_MAX ||
      port.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE ||
      air.getNumberOfChannels() != 1)
    return 1;
  const auto &x = air.getBuffer();
  auto tail = std::lround(air.getSampleRate() * port.getTailTime());
  int open = 0, closed = 0;
  for (int i = 0; i < int(x.size()) + tail; ++i) {
    session->tick(port.getStartTime() + double(i) / air.getSampleRate());
    if (port.getIsPaused() || port.getIsActive() != (i < int(x.size())))
      return 1;
    double edge = 0;
    for (int k = 0; k < int(port.getBuffer().size()); ++k)
      if (i >= k && i - k < int(x.size()))
        edge += port.getBuffer()[k] * x[i - k] * port.getGain();
    open += edge >= limit;
    closed += edge <= -limit;
    if (i + 1 == int(x.size()) && (open != 2 || closed != 1))
      return 1;
  }
  std::cout << port.X3DTimeDependentNode::getDescription() << ", " << closed
            << " complete pulses with " << tail << " tail frame\n";
  return open == 2 && closed == 2 && tail == 1 ? 0 : 1;
}
