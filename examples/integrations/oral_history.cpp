// One headset chooses between two oral histories as a visitor walks the quay.
// The mock catalogue supplies silent placeholders, so no media is fetched.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/AudioClip.hpp"

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
namespace media = x3d::runtime::extract;

int main() try {
  constexpr auto quay = R"(<X3D version="4.0" profile="Full"><Scene>
    <SpatialSound DEF="Pilot" location="0 0 0" priority="0.75">
      <AudioClip DEF="Arrival" containerField="children" url='"arrival.wav"'/>
    </SpatialSound>
    <SpatialSound DEF="Welder" location="6 0 0" priority="0.75">
      <AudioClip DEF="Repairs" containerField="children" url='"repairs.wav"' startTime="1"/>
    </SpatialSound>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(quay, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);

  auto sound = std::make_shared<audio::SoundSystem>(
      std::make_shared<audio::RecordingBackend>());
  sound->setMaxVoices(1);
  sound->setAssetResolver([](const std::string &name, media::AssetKind kind) {
    if (kind != media::AssetKind::Audio)
      return media::AssetResult::makeFailed();
    if (name == "arrival.wav")
      return media::AssetResult::makeReady({8});
    if (name == "repairs.wav")
      return media::AssetResult::makeReady({4});
    return media::AssetResult::makeFailed();
  });
  sound->setAudioDecoder([](const std::vector<std::uint8_t> &bytes) {
    return audio::DecodedAudio{true, std::vector<float>(8000u * bytes.at(0)),
                               8000};
  });
  for (const auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);

  const auto check = [&](double t, float x, const char *expected,
                         double level) {
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation({x, 0, 0})))
      throw std::runtime_error("invalid visitor position");
    ctx.tick(t);
    const auto &voices = sound->voices();
    if (voices.size() != 2 || !voices[0].playing || voices[1].playing ||
        voices[0].node != doc.scene.defs.at(expected).get() ||
        !(std::abs(voices[0].level - level) < 1e-6))
      throw std::runtime_error("unexpected interview or headset level");
    std::cout << t << " s at " << x << " m, " << voices[0].node->getDEF()
              << ", relative level " << voices[0].level << '\n';
  };
  check(0, 1, "Pilot", 1);
  check(1, 1, "Welder",
        0.2); // Above 0.5, newer interviews outrank nearer ones.
  for (const auto &node : doc.scene.rootNodes)
    if (ctx.writeField(node.get(), "priority", 0.5f) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not switch to proximity selection");
  check(2, 1, "Pilot", 1);
  check(3, 3, "Pilot", 1.0 / 3); // Equal levels preserve destination order.
  check(4, 5, "Welder", 1);
  check(5, 5, "Pilot", 0.2); // The four-second interview has ended.
  const auto &repairs = dynamic_cast<const x3d::nodes::AudioClip &>(
      *doc.scene.defs.at("Repairs"));
  if (repairs.getDuration_changed() != 4 || repairs.getIsActive())
    throw std::runtime_error("incorrect interview duration");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Oral history kiosk: " << e.what() << '\n';
  return 1;
}
