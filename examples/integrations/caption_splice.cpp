// Time the next caption after two runs of repeated silent radio frames.
#include "x3d/nodes/SignalPdu.hpp"
#include "x3d/sdk.hpp"
#include <cstddef>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  const auto reel =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <SignalPdu description="Intro" encodingScheme="1" sampleRate="8000"
        samples="8" dataLength="64" data="255 255 255 255 255 255 255 255">
      <MetadataInteger containerField="metadata" name="repeat_count"
          reference="urn:reel:runs" value="1000"/>
    </SignalPdu>
    <SignalPdu description="Cut" encodingScheme="1" sampleRate="16000"
        samples="8" dataLength="64" data="255 255 255 255 255 255 255 255">
      <MetadataInteger containerField="metadata" name="repeat_count"
          reference="urn:reel:runs" value="500"/>
    </SignalPdu>
    <SignalPdu description="Lost clock" encodingScheme="1"
        samples="1" dataLength="8" data="255"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML);
  // The archive passes through a JSON editor before the captioner sees it.
  const auto edit = sdk::parseDocument(sdk::JsonWriter{}.writeDocument(reel),
                                       sdk::Encoding::JSON);
  double ms = 0;
  int skipped = 0;
  for (const auto &node : edit.scene.rootNodes) {
    const auto &frame = dynamic_cast<const x3d::nodes::SignalPdu &>(*node);
    if (frame.getSampleRate() <= 0) {
      ++skipped;
      continue;
    }
    // This reel uses one octet per sample.
    if (frame.getEncodingScheme() != 1 || frame.getSamples() <= 0 ||
        frame.getDataLength() != frame.getSamples() * 8 ||
        std::size_t(frame.getSamples()) != frame.getData().size())
      return 1;
    const auto meta =
        sdk::readField<x3d::core::SFNode>(frame, "metadata").value();
    if (!meta || sdk::readField<std::string>(*meta, "name") != "repeat_count")
      return 2;
    const int copies =
        sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
    ms += 1000.0 * copies * frame.getSamples() / frame.getSampleRate();
    std::cout << frame.getDescription() << " ends at " << ms << " ms\n";
  }
  std::cout << skipped << " untimed frames excluded\n";
  return skipped != 1 || ms != 1250;
}
