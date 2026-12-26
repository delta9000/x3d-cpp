// Estimate a table skittle ball's speed from two contact strips.
// The host reads one mono trace per merger slot, in authored order.
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <optional>

namespace sdk = x3d::sdk;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <ChannelMerger DEF="Strips" description="Practice lane" gain=".5" enabled="true"
     channelCountMode="EXPLICIT" channelInterpretation="DISCRETE">
   <MetadataDouble containerField="metadata" name="pitch" reference="urn:lane:mm" value="1.5"/>
   <BufferAudioSource sampleRate="8000" numberOfChannels="1" buffer=".25 .75 0 0 0 0"/>
   <BufferAudioSource sampleRate="8000" numberOfChannels="1" buffer="0 0 .25 0 0 -.75"/>
  </ChannelMerger>
 </AudioDestination>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &strips =
      dynamic_cast<x3d::nodes::ChannelMerger &>(*doc.scene.defs.at("Strips"));
  double mm =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*strips.getMetadata())
          .getValue()
          .at(0);
  auto speed = [&]() -> std::optional<double> {
    if (!strips.getEnabled() ||
        strips.getChannelCountMode() !=
            x3d::core::ChannelCountModeChoices::EXPLICIT ||
        strips.getChannelInterpretation() !=
            x3d::core::ChannelInterpretationChoices::DISCRETE)
      return {};
    auto arrival = [&](int slot) -> std::optional<double> {
      auto &trace = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
          *strips.getChildren().at(slot));
      const auto &v = trace.getBuffer();
      auto hit = std::find_if(v.begin(), v.end(), [&](float sample) {
        return std::abs(sample) * strips.getGain() > .25f;
      });
      if (hit == v.end() || trace.getNumberOfChannels() != 1 ||
          trace.getSampleRate() <= 0)
        return {};
      return double(hit - v.begin()) / trace.getSampleRate();
    };
    auto a = arrival(0), b = arrival(1);
    if (!a || !b || *b <= *a)
      return {};
    return .001 * mm / (*b - *a);
  };
  auto result = speed();
  if (!result || std::abs(*result - 3) > 1e-6)
    return 1;
  std::cout << strips.getDescription() << ", " << *result << " m/s\n";
  auto first = strips.getChildren().front();
  strips.setChildren({first, first});
  return speed() ? 1 : 0;
}
