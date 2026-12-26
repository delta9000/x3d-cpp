// Commission a broadcast meter with steady input levels in dBFS. A host
// backend supplies scalar telemetry only. No samples or devices are needed.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/DynamicsCompressor.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

namespace {
struct Meter : audio::RecordingBackend {
  std::optional<float> level;
  audio::AudioMeasurements
  measurements(audio::NodeHandle handle) const override {
    audio::AudioMeasurements result;
    if (!level)
      return result;
    for (const auto &op : creates) {
      if (op.handle != handle)
        continue;
      const auto &p = op.params;
      if (op.kind == audio::NodeKind::Compressor) {
        // Static hard knee after the attack or release has settled.
        if (p.knee != 0 || !(p.ratio >= 1))
          throw std::runtime_error("expected a hard knee and positive ratio");
        const float excess = std::max(0.0f, *level - p.threshold);
        result.reduction = excess / p.ratio - excess;
      } else if (op.kind == audio::NodeKind::Analyser) {
        result.frequencyBinCount = p.fftSize / 2;
      }
    }
    return result;
  }
};
} // namespace

int main() try {
  constexpr auto rack = R"(<X3D profile="Full" version="4.0"><Scene>
    <AudioDestination>
      <Analyser DEF="Spectrum" fftSize="1024">
        <DynamicsCompressor DEF="Voice" threshold="-18" knee="0" ratio="4"/>
      </Analyser>
    </AudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(rack, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto meter = std::make_shared<Meter>();
  auto sound = std::make_shared<audio::SoundSystem>(meter);
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);

  const auto &voice = dynamic_cast<const x3d::nodes::DynamicsCompressor &>(
      *doc.scene.defs.at("Voice"));
  auto &spectrum =
      dynamic_cast<x3d::nodes::Analyser &>(*doc.scene.defs.at("Spectrum"));
  const auto check = [&](double t, std::optional<float> input, float expected) {
    meter->level = input;
    ctx.tick(t);
    const float attenuation = voice.getReduction();
    const int bins = spectrum.getFrequencyBinCount();
    if (bins != 512 || attenuation != expected || sound->analyserData(spectrum))
      throw std::runtime_error("unexpected meter reading or spectrum");
    std::cout << bins << " bins, " << attenuation << " dB reduction, ";
    if (input)
      std::cout << *input << " dBFS in, " << *input - attenuation
                << " dBFS out\n";
    else
      std::cout << "telemetry missing, previous reading retained\n";
  };

  // A 12 dB excess becomes 3 dB. Missing telemetry must not erase that
  // reading, whereas a valid measurement at the threshold resets it.
  check(0, -30, 0);
  check(1, -6, 9);
  check(2, std::nullopt, 9);
  check(3, -18, 0);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Broadcast meter failed: " << e.what() << '\n';
  return 1;
}
