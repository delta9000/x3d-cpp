// Count pebble impacts in two sorting bins. A sequencer scans the full
// bin, the empty bin, then a third lane absent from the recording.
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelSelector.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include "x3d/session.hpp"
#include <cstddef>
#include <iostream>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <IntegerSequencer DEF="Scan" key="0 .5 1" keyValue="1 0 2"/>
  <AudioDestination>
   <ChannelSelector DEF="Bin" description="Gravel sieve" channelCountMode="EXPLICIT"
     channelInterpretation="DISCRETE" enabled="true" gain=".5">
    <MetadataFloat containerField="metadata" name="trip" reference="urn:sieve:level" value=".3"/>
    <BufferAudioSource numberOfChannels="2" sampleRate="8000"
      buffer="0 .2 0 0 .4 0 0 0   0 .75 .8 0 .7 0 .95 0"/>
   </ChannelSelector>
  </AudioDestination>
  <ROUTE fromNode="Scan" fromField="value_changed" toNode="Bin" toField="set_channelSelection"/>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto session = sdk::RuntimeSession::create(std::move(doc));
  const auto &defs = session->scene().defs;
  auto &bin =
      dynamic_cast<const x3d::nodes::ChannelSelector &>(*defs.at("Bin"));
  auto &source = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *bin.getChildren().at(0));
  auto trip =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*bin.getMetadata())
          .getValue()
          .at(0);
  if (!bin.getEnabled() ||
      bin.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::EXPLICIT ||
      bin.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE ||
      source.getNumberOfChannels() != 2)
    return 1;
  auto count = [&](float fraction) {
    if (session->context().postEvent(defs.at("Scan").get(), "set_fraction",
                                     fraction) != sdk::FieldWriteResult::Ok)
      return -2;
    session->tick(fraction);
    int lane = bin.getChannelSelection();
    if (lane < 0 || lane >= source.getNumberOfChannels())
      return -1;
    const auto &samples = source.getBuffer();
    auto frames = samples.size() / 2;
    int hits = 0;
    bool above = false;
    for (std::size_t i = 0; i < frames; ++i) {
      bool high = samples.at(lane * frames + i) * bin.getGain() > trip;
      if (high && !above)
        ++hits;
      above = high;
    }
    std::cout << bin.getDescription() << " lane " << lane << ", " << hits
              << " pebbles\n";
    return hits;
  };
  return count(0) == 3 && count(.5f) == 0 && count(1) == -1 ? 0 : 1;
}
