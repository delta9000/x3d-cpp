// Dry-run an aviary recorder's channel budget. Probe each new nest camera
// with a 1 ms synthetic block, falling back in streamIdentifier order.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <vector>

namespace audio = x3d::runtime;
namespace sdk = x3d::sdk;
using Names = x3d::core::MFString;

namespace {
struct Probe : audio::RecordingBackend {
  audio::NodeHandle source = 0;
  int width = 0;
  void setAudioInput(audio::NodeHandle h,
                     audio::AudioInputCallback read) override {
    source = h;
    std::vector<float> frame;
    width = read ? read(8, 8000, frame) : 0;
    if (frame.size() != 8u * width)
      width = -1;
  }
  audio::AudioMeasurements measurements(audio::NodeHandle h) const override {
    audio::AudioMeasurements result;
    if (h == source)
      result.channelCount = width;
    return result;
  }
};
} // namespace

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <AudioDestination>
     <StreamAudioSource DEF="Nest" streamIdentifier='"absent" "owl"'/>
   </AudioDestination>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  int opens = 0;
  auto sound = std::make_shared<audio::SoundSystem>(std::make_shared<Probe>());
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);
  auto &nest =
      dynamic_cast<x3d::nodes::StreamAudioSource &>(*doc.scene.defs.at("Nest"));
  sound->setAudioInputOpener(
      [&](const audio::AudioStreamRequest &r) -> audio::AudioInputCallback {
        ++opens;
        for (const auto &id : r.streamIdentifier) {
          int channels = id == "owl" ? 2 : id == "wren" ? 1 : 0;
          if (channels)
            return [channels](int n, float, std::vector<float> &data) {
              data.assign(n * channels, .125f);
              return channels;
            };
        }
        return {};
      });
  const auto check = [&](int t, Names ids, int expected) {
    if (ctx.writeField(&nest, "streamIdentifier", ids) !=
        sdk::FieldWriteResult::Ok)
      return false;
    ctx.tick(t);
    const int bytes = nest.getChannelCount() * 8000 * 2; // 16-bit PCM.
    std::cout << t << " s, " << bytes << " bytes/s, " << opens << " opens\n";
    return bytes == expected;
  };
  return check(0, {"absent", "owl"}, 32000) &&
                 check(1, {"wren", "owl"}, 16000) &&
                 check(2, {"wren", "owl"}, 16000) && check(3, {"absent"}, 0) &&
                 opens == 3
             ? 0
             : 1;
}
