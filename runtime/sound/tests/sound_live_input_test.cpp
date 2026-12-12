#include "AudioBackend.hpp"
#include "AudioStreams.hpp"
#include "doctest/doctest.h"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"

#include <cstddef>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test::sound_detail;

namespace {

// A host input that writes a constant level and counts its pulls.
struct ConstantInput {
  float level = 0.25f;
  int channels = 1;
  int pulls = 0;
  std::vector<AudioStreamRequest> opened;

  AudioInputOpener opener() {
    return [this](const AudioStreamRequest &r) -> AudioInputCallback {
      opened.push_back(r);
      if (!r.streamIdentifier.empty() && r.streamIdentifier.front() == "missing") return {};
      return [this](int frames, float, std::vector<float> &out) {
        ++pulls;
        out.assign(static_cast<std::size_t>(frames) * channels, level);
        if (channels == 2)
          for (std::size_t i = 1; i < out.size(); i += 2) out[i] = -level;
        return channels;
      };
    };
  }
};

} // namespace

TEST_SUITE_BEGIN("sound_live_input");

TEST_CASE("StreamAudioSource plays the host input through the graph") {
  auto src = std::make_shared<StreamAudioSource>();
  src->setStreamIdentifier(MFString{"peer-a", "peer-b"});
  auto gain = std::make_shared<Gain>();
  gain->setGain(0.5f);
  gain->setChildren(MFNode{asNode(src)});
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{asNode(gain)});

  LiveScene s;
  ConstantInput input;
  s.sound->setAudioInputOpener(input.opener());
  s.clock->attach(src.get(), s.ctx);
  s.clock->attach(gain.get(), s.ctx);
  s.sound->attach(dest.get(), s.ctx);
  REQUIRE(input.opened.size() == 1);
  CHECK(input.opened[0].kind == AudioStreamRequest::Kind::Stream);
  CHECK(input.opened[0].streamIdentifier == MFString{"peer-a", "peer-b"});
  CHECK(input.opened[0].node == src.get());

  s.step(0.0);
  s.step(0.1);
  CHECK(src->getIsActive());
  std::vector<float> out;
  s.sound->render(kFrames, kRate, out);
  CHECK(mean(out) == doctest::Approx(0.125f));
  CHECK(input.pulls == 1);

  // A new identifier reopens the input; an unavailable stream is silent.
  src->setStreamIdentifier(MFString{"missing"});
  s.step(0.2);
  REQUIRE(input.opened.size() == 2);
  CHECK(input.opened[1].streamIdentifier == MFString{"missing"});
  s.sound->render(kFrames, kRate, out);
  CHECK(mean(out) == doctest::Approx(0.0f));

  src->setStreamIdentifier(MFString{"peer-c"});
  src->setGain(2.0f);
  s.step(0.3);
  s.sound->render(kFrames, kRate, out);
  CHECK(mean(out) == doctest::Approx(0.25f));

  // Stopped and disabled sources do not pull the input.
  const int pulls = input.pulls;
  src->setEnabled(false);
  s.step(0.4);
  s.sound->render(kFrames, kRate, out);
  CHECK(mean(out) == doctest::Approx(0.0f));
  CHECK(input.pulls == pulls);
}

TEST_CASE("MicrophoneSource opens its device and keeps stereo input") {
  auto mic = std::make_shared<MicrophoneSource>();
  mic->setMediaDeviceID("usb-mic");
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{asNode(mic)});

  LiveScene s;
  ConstantInput input;
  input.channels = 2;
  s.clock->attach(mic.get(), s.ctx);
  s.sound->attach(dest.get(), s.ctx);
  s.step(0.0);
  s.step(0.1);
  std::vector<float> lr;
  s.sound->renderStereo(kFrames, kRate, lr);
  CHECK(mean(lr) == doctest::Approx(0.0f));
  CHECK(lr[0] == doctest::Approx(0.0f));

  // An opener set after attachment reopens the source.
  s.sound->setAudioInputOpener(input.opener());
  REQUIRE(input.opened.size() == 1);
  CHECK(input.opened[0].kind == AudioStreamRequest::Kind::Microphone);
  CHECK(input.opened[0].mediaDeviceID == "usb-mic");
  s.sound->renderStereo(kFrames, kRate, lr);
  CHECK(lr[0] == doctest::Approx(0.25f));
  CHECK(lr[1] == doctest::Approx(-0.25f));

  mic->setMediaDeviceID("headset");
  s.step(0.2);
  REQUIRE(input.opened.size() == 2);
  CHECK(input.opened[1].mediaDeviceID == "headset");

  // The mono render downmixes the stereo stream.
  std::vector<float> mono;
  s.sound->render(kFrames, kRate, mono);
  CHECK(mono[0] == doctest::Approx(0.0f));

  // A host that rejects the requested capture device supplies no callback.
  s.sound->setAudioInputOpener([&](const AudioStreamRequest &request) -> AudioInputCallback {
    CHECK(request.kind == AudioStreamRequest::Kind::Microphone);
    CHECK(request.mediaDeviceID == "headset");
    return {};
  });
  s.sound->renderStereo(kFrames, kRate, lr);
  CHECK(lr == std::vector<float>(2 * kFrames, 0.0f));
}

TEST_CASE("Live inputs only pull PCM while their source clock runs") {
  std::shared_ptr<X3DSoundSourceNode> source;
  SUBCASE("stream") { source = std::make_shared<StreamAudioSource>(); }
  SUBCASE("microphone") { source = std::make_shared<MicrophoneSource>(); }

  source->setStartTime(1);
  source->setPauseTime(2);
  source->setStopTime(4);
  ConstantInput input;
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren({source});
  LiveScene s;
  s.sound->setAudioInputOpener(input.opener());
  s.clock->attach(source.get(), s.ctx);
  s.sound->attach(dest.get(), s.ctx);

  const auto render = [&](double tick, float level, int pulls) {
    s.step(tick);
    MFFloat pcm;
    s.sound->render(4, kRate, pcm);
    CHECK(pcm == MFFloat(4, level));
    CHECK(input.pulls == pulls);
  };
  render(0, 0, 0);
  render(1, input.level, 1);
  CHECK(source->getIsActive());
  render(2, 0, 1);
  CHECK(source->getIsPaused());
  s.ctx.postEvent(source.get(), "resumeTime", SFTime{3});
  render(3, input.level, 2);
  CHECK_FALSE(source->getIsPaused());
  render(4, 0, 2);
  CHECK_FALSE(source->getIsActive());
  CHECK(source->getElapsedTime() == 2);
}

TEST_SUITE_END();
