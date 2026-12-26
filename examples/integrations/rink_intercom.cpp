// Stress-test the judges' and rink-side intercom feeds with simultaneous
// full-scale pulses. The separate replay bus must stay out of the house sum.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

namespace audio = x3d::runtime;
namespace sdk = x3d::sdk;

namespace {
// Inject one calibration pulse per destination at its latest gain setting.
struct Pulse : audio::RecordingBackend {
  void render(audio::NodeHandle dst, int frames, float hz,
              std::vector<float> &out) override {
    RecordingBackend::render(dst, frames, hz, out);
    if (out.empty())
      return;
    for (const auto &event : setParams)
      if (event.node == dst && event.param == audio::Param::Gain)
        out.front() = event.value;
  }
};
} // namespace

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <AudioDestination DEF="Judges" gain=".75"/>
   <AudioDestination DEF="Rink" gain=".5"/>
   <StreamAudioDestination DEF="Replay" gain=".875"/>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto sound = std::make_shared<audio::SoundSystem>(std::make_shared<Pulse>());
  for (const auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);
  std::vector<float> replay, mix;
  sound->setAudioOutputSink([&](const audio::AudioStreamOutput &block) {
    replay.push_back(block.samples->at(0));
  });
  const auto test = [&](double t, float expected) {
    ctx.tick(t);
    sound->renderMix(80, 8000, 1, mix);
    if (mix.size() != 80)
      return false;
    const float peak = *std::max_element(mix.begin(), mix.end());
    std::cout << "House peak " << 20 * std::log10(peak) << " dBFS, replay "
              << replay.at(0) << " full scale\n";
    return peak == expected && std::count(mix.begin(), mix.end(), 0.f) == 79;
  };
  if (!test(0, 1.25f))
    return 1;
  // Leave at least 1 dB of headroom, retaining the judges' level.
  if (ctx.writeField(doc.scene.defs.at("Rink").get(), "gain", .125f) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  return test(.01, .875f) && replay == std::vector<float>{.875f, .875f} ? 0 : 1;
}
