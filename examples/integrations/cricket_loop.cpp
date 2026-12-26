// A simulated nocturnal insect exhibit loads its repeating half-second
// chirp late. Rejoin the loop at the scene phase, including playback pitch.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/sdk.hpp"

#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
namespace assets = audio::extract;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <AudioDestination><AudioClip DEF="Cricket" containerField="children"
      url='"field" "synthetic"' loop="true" pitch="1.5"/></AudioDestination>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  bool arrived = false;
  int backups = 0;
  auto log = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(log);
  sound->setAssetResolver([&](const std::string &key, assets::AssetKind kind) {
    if (kind != assets::AssetKind::Audio)
      return assets::AssetResult::makeFailed();
    if (key == "field")
      return arrived ? assets::AssetResult::makeReady({0})
                     : assets::AssetResult::makePending();
    if (key != "synthetic")
      return assets::AssetResult::makeFailed();
    ++backups;
    return assets::AssetResult::makeReady({1});
  });
  sound->setAudioDecoder([](const std::vector<std::uint8_t> &bytes) {
    if (!bytes.at(0))
      return audio::DecodedAudio{}; // Unreadable field record.
    std::vector<float> pulse(4000);
    pulse[3000] = 1;
    return audio::DecodedAudio{true, pulse, 8000};
  });
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  // Let the media clock deliver elapsedTime before binding late PCM.
  const auto step = [&](double t) {
    ctx.tick(t);
    sound->update(t, ctx);
    ctx.process();
  };
  const auto &clip = dynamic_cast<const x3d::nodes::AudioClip &>(
      *doc.scene.defs.at("Cricket"));
  step(0);
  step(1);
  if (backups || !clip.getIsActive() || clip.getDuration_changed() != -1)
    return 1;
  arrived = true;
  step(1.25);
  step(1.5);
  const auto &buffer = log->creates.back().params;
  std::cout << backups << " fallback loads, " << clip.getDuration_changed()
            << " s period, joined at frame " << buffer.bufferStartFrame << '\n';
  // 1.25 s x 1.5 = 3 full loops plus 375 ms, the first marked sample.
  return backups == 1 && clip.getDuration_changed() == .5 && buffer.loop &&
                 buffer.bufferStartFrame == 3000 && buffer.samples.at(3000) == 1
             ? 0
             : 1;
}
