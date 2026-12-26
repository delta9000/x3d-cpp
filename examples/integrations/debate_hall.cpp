// Dry-run a debating hall's floor handoff and recess policy. The opener
// checks device requests only. No microphone is opened or data transmitted.
#include "AudioStreams.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() try {
  constexpr auto hall = R"(<X3D profile="Full" version="4.0"><Scene>
    <StreamAudioDestination DEF="Floor" streamIdentifier='"debate"' mediaDeviceID="relay">
      <MicrophoneSource DEF="Lectern" mediaDeviceID="chair"/>
    </StreamAudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(hall, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto &floor = dynamic_cast<x3d::nodes::StreamAudioDestination &>(
      *doc.scene.defs.at("Floor"));
  auto *mic = doc.scene.defs.at("Lectern").get();

  std::vector<std::string> requests;
  int callbacks = 0, eligibleFrames = 0;
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  sound->setAudioInputOpener([&](const audio::AudioStreamRequest &r) {
    if (r.kind != audio::AudioStreamRequest::Kind::Microphone || r.node != mic)
      throw std::runtime_error("unexpected floor input");
    requests.push_back(r.mediaDeviceID);
    return audio::AudioInputCallback{}; // Simulate unavailable hardware.
  });
  sound->setAudioOutputSink([&](const audio::AudioStreamOutput &o) {
    if (o.node != &floor || !o.streamIdentifier || !o.mediaDeviceID ||
        *o.streamIdentifier != x3d::core::MFString{"debate"} ||
        *o.mediaDeviceID != "relay" || o.sampleRate != 48000 ||
        o.channels != 2 || o.frames != 480 || !o.samples ||
        o.samples->size() != 960 ||
        !std::ranges::all_of(*o.samples, [](float v) { return v == 0; }))
      throw std::runtime_error("unexpected relay block");
    ++callbacks;
    // Recess must also suppress the host's packet dispatch.
    if (floor.getEnabled())
      eligibleFrames += o.frames;
  });
  sound->attach(&floor, ctx);
  ctx.addSystem(sound);
  ctx.tick(0);
  if (sound->destinationCount() != 0 || sound->streamDestinationCount() != 1 ||
      graph->connects.size() != 1 || floor.getIsActive())
    throw std::runtime_error("incorrect relay wiring");

  const auto block = [&](int number, const std::string &device, bool enabled,
                         int expectedFrames) {
    if (ctx.writeField(mic, "mediaDeviceID", device) !=
            sdk::FieldWriteResult::Ok ||
        ctx.writeField(&floor, "enabled", enabled) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("floor handoff rejected");
    ctx.tick(number * 0.01);
    sound->renderStreams(480, 48000, 2);
    ctx.tick(number * 0.01 + 0.005);
    if (callbacks != number || requests.empty() || requests.back() != device ||
        floor.getIsActive() != enabled || eligibleFrames != expectedFrames)
      throw std::runtime_error("incorrect handoff or recess count");
    std::cout << device << ", relay active " << floor.getIsActive() << ", "
              << callbacks << " callbacks, " << eligibleFrames / 48
              << " ms eligible\n";
  };
  block(1, "chair", true, 480);
  block(2, "proposer", true, 960);
  block(3, "proposer", false, 960);
  block(4, "opposition", true, 1440);
  ctx.tick(0.06); // No pull during this interval.
  if (floor.getIsActive() ||
      requests != std::vector<std::string>{"chair", "proposer", "opposition"})
    throw std::runtime_error("stale relay or redundant device request");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Debate hall: " << e.what() << '\n';
  return 1;
}
