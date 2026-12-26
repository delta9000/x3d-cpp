// Replay a lamp drive trace at two samples per second. A dark lead-in
// runs once. Only the middle four samples repeat during the flash test.
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto stand = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<AudioDestination><BufferAudioSource DEF="Lamp" description="Fresnel beacon"
  numberOfChannels="1" sampleRate="8192" playbackRate=".000244140625"
  buffer="0 0 1 1 0 0 0 0" loop="true" loopStart=".000244140625" loopEnd=".000732421875"
  startTime="1" pauseTime="2" resumeTime=".5" stopTime="7">
 <MetadataFloat containerField="metadata" name="power" reference="urn:lamp:watts" value="35"/>
</BufferAudioSource></AudioDestination></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &lamp = dynamic_cast<x3d::nodes::BufferAudioSource &>(
      *stand->scene().defs.at("Lamp"));
  double watts =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*lamp.getMetadata())
          .getValue()
          .at(0);
  stand->tick(1);
  stand->tick(2);
  if (!lamp.getIsPaused() || !lamp.getLoop())
    return 1;
  if (stand->context().writeField(&lamp, "resumeTime", 3.) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  stand->tick(3);
  stand->tick(7);
  if (lamp.getIsActive() || lamp.getElapsedTime() != 5)
    return 1;
  const int first = std::lround(lamp.getLoopStart() * lamp.getSampleRate());
  const int end = std::lround(lamp.getLoopEnd() * lamp.getSampleRate());
  const double hz = lamp.getSampleRate() * lamp.getPlaybackRate();
  if (first >= end || end > int(lamp.getBuffer().size()) || hz <= 0)
    return 1;
  double joules = 0;
  for (int frame = 0; frame < lamp.getElapsedTime() * hz; ++frame) {
    int index = frame < end ? frame : first + (frame - end) % (end - first);
    joules += lamp.getBuffer().at(index) * watts / hz;
  }
  std::cout << sdk::readField<std::string>(lamp, "description").value() << ", "
            << joules << " J over " << lamp.getElapsedTime()
            << " s of operation\n";
  return joules == 70 && first == 2 && end == 6 ? 0 : 1;
}
