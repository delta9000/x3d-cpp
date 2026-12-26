// Recover fan speed from a synthetic blade-pass trace. The host computes
// a rectangular-window spectrum and scales the strongest bin for a panel.
#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <AudioDestination>
   <Analyser DEF="Fan" description="Bench fan" fftSize="32" frequencyBinCount="16" gain=".5"
    smoothingTimeConstant=".5" minDecibels="-30" maxDecibels="-10" enabled="true"
    channelCountMode="CLAMPED_MAX" channelInterpretation="DISCRETE" tailTime="0">
    <MetadataInteger containerField="metadata" name="blades" reference="urn:impeller:count" value="8"/>
    <BufferAudioSource numberOfChannels="1" sampleRate="8000" buffer="1 .707 0 -.707 -1 -.707 0 .707
     1 .707 0 -.707 -1 -.707 0 .707 1 .707 0 -.707 -1 -.707 0 .707 1 .707 0 -.707 -1 -.707 0 .707"/>
   </Analyser>
  </AudioDestination>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &meter = dynamic_cast<x3d::nodes::Analyser &>(*doc.scene.defs.at("Fan"));
  const auto &trace = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *meter.getChildren().at(0));
  const int blades =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*meter.getMetadata())
          .getValue()
          .at(0);
  const int n = meter.getFftSize();
  if (!meter.getEnabled() || n != int(trace.getBuffer().size()) ||
      2 * meter.getFrequencyBinCount() != n ||
      meter.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE ||
      meter.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::CLAMPED_MAX ||
      !meter.hasFixedZeroTailTime())
    return 1;
  double peak = 0;
  int bin = 0;
  for (int k = 1; k < meter.getFrequencyBinCount(); ++k) {
    std::complex<double> sum{};
    for (int j = 0; j < n; ++j)
      sum += double(trace.getBuffer()[j]) *
             std::polar(1., -2 * std::numbers::pi * j * k / n);
    const double magnitude = 2 * std::abs(sum) * meter.getGain() / n;
    if (magnitude > peak) {
      peak = magnitude;
      bin = k;
    }
  }
  // First frame after silence. The smoother blends linear magnitudes.
  double db = 20 * std::log10(peak * (1 - meter.getSmoothingTimeConstant()));
  auto pixel = std::lround(
      255 * std::clamp((db - meter.getMinDecibels()) /
                           (meter.getMaxDecibels() - meter.getMinDecibels()),
                       0., 1.));
  double rpm = 60. * bin * trace.getSampleRate() / n / blades;
  meter.setFftSize(64);
  std::cout << meter.X3DTimeDependentNode::getDescription() << ", " << rpm
            << " rpm, brightness " << pixel << "/255, after resizing "
            << meter.getFrequencyBinCount() << " bins\n";
  return rpm == 7500 && pixel == 229 && meter.getFrequencyBinCount() == 16 ? 0
                                                                           : 1;
}
