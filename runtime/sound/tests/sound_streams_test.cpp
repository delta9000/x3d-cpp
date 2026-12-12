// Live audio (§16.4.14 MicrophoneSource, §16.4.20 StreamAudioSource,
// §16.4.19 StreamAudioDestination), destination enabled/isActive, and the
// BufferAudioSource loop region, reverse playback, length outputs and url.
#include "doctest/doctest.h"
#include "AudioBackend.hpp"
#include "AudioStreams.hpp"
#include "MediaTimeSystem.hpp"
#include "SoundSystem.hpp"
#include "SoundTimeSystem.hpp"
#include "dsp/BuiltinDspBackend.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "ViewpointBindSystem.hpp"
#include "tests/dsp_metrics.hpp"

#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Layer.hpp"
#include "x3d/nodes/LayerSet.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {

constexpr float kRate = 48000.0f;
constexpr int kFrames = 256;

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

template <class Node> SFNode asNode(const std::shared_ptr<Node> &n) {
  return std::static_pointer_cast<X3DNode>(n);
}

struct LiveScene {
  X3DExecutionContext ctx;
  std::shared_ptr<SoundTimeSystem> clock = std::make_shared<SoundTimeSystem>();
  std::shared_ptr<SoundSystem> sound =
      std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());

  LiveScene() { ctx.addSystem(clock); }
  void step(double t) {
    ctx.tick(t);
    sound->update(t, ctx);
    ctx.process(); // deliver the outputs update posted
  }
};

float mean(const std::vector<float> &v) {
  double s = 0.0;
  for (float x : v) s += x;
  return v.empty() ? 0.0f : static_cast<float>(s / double(v.size()));
}

} // namespace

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

TEST_CASE("ListenerPointSource feeds independent spatial mixes to stream destinations") {
  auto pcm = std::make_shared<BufferAudioSource>();
  pcm->setBuffer({0.5f});
  pcm->setSampleRate(kRate);
  pcm->setLoop(true);
  auto spatial = std::make_shared<SpatialSound>();
  spatial->setRolloffFactor(0);
  spatial->setChildren({pcm});
  auto left = std::make_shared<ListenerPointSource>();
  left->setPosition({-2, 0, 0});
  auto right = std::make_shared<ListenerPointSource>();
  right->setPosition({2, 0, 0});
  right->setGain(0.5f);
  right->setStartTime(1);
  right->setPauseTime(2);
  right->setStopTime(4);
  auto leftStream = std::make_shared<StreamAudioDestination>();
  leftStream->setChildren({left});
  auto rightStream = std::make_shared<StreamAudioDestination>();
  auto processor = std::make_shared<Gain>();
  processor->setChildren({right});
  rightStream->setChildren({processor});

  Scene scene;
  scene.rootNodes = {spatial, leftStream, rightStream};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  auto mediaClock = std::make_shared<MediaTimeSystem>();
  mediaClock->attach(pcm.get(), s.ctx);
  s.ctx.addSystem(mediaClock);
  s.clock->attach(left.get(), s.ctx);
  s.clock->attach(right.get(), s.ctx);
  s.clock->attach(processor.get(), s.ctx);
  for (const auto &root : scene.rootNodes) s.sound->attach(root.get(), s.ctx);
  MFFloat leftPcm, rightPcm;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &block) {
    if (block.node == leftStream.get()) leftPcm = *block.samples;
    if (block.node == rightStream.get()) rightPcm = *block.samples;
  });
  const auto read = [&](double now, float leftL, float leftR, float rightL, float rightR) {
    s.step(now);
    s.sound->renderStreams(1, kRate);
    REQUIRE(leftPcm.size() == 2);
    REQUIRE(rightPcm.size() == 2);
    CHECK(leftPcm[0] == doctest::Approx(leftL));
    CHECK(leftPcm[1] == doctest::Approx(leftR));
    CHECK(rightPcm[0] == doctest::Approx(rightL));
    CHECK(rightPcm[1] == doctest::Approx(rightR));
  };

  read(0, 0, 0.5f, 0, 0);
  left->setEnabled(false);
  read(1, 0, 0, 0.25f, 0);
  CHECK(right->getIsActive());
  left->setEnabled(true);
  right->setPosition({-2, 0, 0});
  read(2, 0, 0.5f, 0, 0);
  CHECK(right->getIsPaused());
  s.ctx.postEvent(right.get(), "resumeTime", SFTime{3});
  read(3, 0, 0.5f, 0, 0.25f);
  CHECK_FALSE(right->getIsPaused());
  read(4, 0, 0.5f, 0, 0);
  CHECK_FALSE(right->getIsActive());
  CHECK(right->getElapsedTime() == 2);
  s.sound->detach(spatial.get(), s.ctx);
  read(5, 0, 0, 0, 0);
}

TEST_CASE("Listener recordings share one live input block per stream render") {
  std::shared_ptr<X3DSoundSourceNode> input;
  AudioStreamRequest::Kind kind = AudioStreamRequest::Kind::Stream;
  SUBCASE("incoming stream") {
    input = std::make_shared<StreamAudioSource>();
  }
  SUBCASE("microphone") {
    input = std::make_shared<MicrophoneSource>();
    kind = AudioStreamRequest::Kind::Microphone;
  }

  auto emitter = std::make_shared<SpatialSound>();
  emitter->setRolloffFactor(0);
  emitter->setChildren({input});
  auto left = std::make_shared<ListenerPointSource>();
  left->setPosition({-2, 0, 0});
  auto right = std::make_shared<ListenerPointSource>();
  right->setPosition({2, 0, 0});
  auto leftOut = std::make_shared<StreamAudioDestination>();
  leftOut->setChildren({left});
  auto rightOut = std::make_shared<StreamAudioDestination>();
  rightOut->setChildren({right});
  auto leftCopy = std::make_shared<StreamAudioDestination>();
  leftCopy->setChildren({left});

  Scene scene;
  scene.rootNodes = {emitter, leftOut, rightOut, leftCopy};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  int pulls = 0;
  s.sound->setAudioInputOpener([&](const AudioStreamRequest &request) -> AudioInputCallback {
    CHECK(request.kind == kind);
    return [&](int frames, float, MFFloat &out) {
      REQUIRE(frames == 2);
      const float block = static_cast<float>(++pulls) / 8;
      out = {block, -block};
      return 1;
    };
  });
  s.clock->attach(input.get(), s.ctx);
  s.clock->attach(left.get(), s.ctx);
  s.clock->attach(right.get(), s.ctx);
  for (const auto &root : scene.rootNodes) s.sound->attach(root.get(), s.ctx);
  s.step(0);

  std::vector<const X3DNode *> delivered;
  MFFloat leftPcm, rightPcm, copyPcm;
  std::vector<int> callbackSequence;
  s.sound->setAudioOutputSink([&, sequence = 0](const AudioStreamOutput &block) mutable {
    callbackSequence.push_back(++sequence);
    delivered.push_back(block.node);
    if (block.node == leftOut.get()) leftPcm = *block.samples;
    if (block.node == rightOut.get()) rightPcm = *block.samples;
    if (block.node == leftCopy.get()) copyPcm = *block.samples;
  });

  for (int number : {1, 2}) {
    delivered.clear();
    std::vector<MFFloat> audible;
    if (number == 1)
      s.sound->renderStreams(2, kRate);
    else
      s.sound->renderAllDestinations(2, kRate, 2, audible);
    CHECK(pulls == number);
    CHECK(delivered == std::vector<const X3DNode *>{leftOut.get(), rightOut.get(), leftCopy.get()});
    const float block = static_cast<float>(number) / 8;
    REQUIRE(leftPcm.size() == 4);
    REQUIRE(rightPcm.size() == 4);
    CHECK(leftPcm[0] == doctest::Approx(0));
    CHECK(leftPcm[1] == doctest::Approx(block));
    CHECK(leftPcm[2] == doctest::Approx(0));
    CHECK(leftPcm[3] == doctest::Approx(-block));
    CHECK(rightPcm == MFFloat{block, 0, -block, 0});
    CHECK(copyPcm == leftPcm);
    if (number == 2) {
      REQUIRE(audible.size() == 1);
      CHECK(audible.front() == leftPcm);
    }
  }
  CHECK(callbackSequence == std::vector<int>{1, 2, 3, 4, 5, 6});
}

TEST_CASE("ListenerPointSource pulls classic Sound without advancing the audible PCM cursor") {
  auto pcm = std::make_shared<BufferAudioSource>();
  pcm->setBuffer({0.25f, 0.5f, 0.75f, 1.0f});
  pcm->setSampleRate(kRate);
  pcm->setLoop(true);
  pcm->setStartTime(1.0);
  auto emitter = std::make_shared<Sound>();
  emitter->setSpatializeUnchecked(false);
  emitter->setMinBack(20);
  emitter->setMinFront(20);
  emitter->setMaxBack(20);
  emitter->setMaxFront(20);
  emitter->setChildren({pcm});
  auto listener = std::make_shared<ListenerPointSource>();
  listener->setStartTime(1);
  auto stream = std::make_shared<StreamAudioDestination>();
  stream->setChildren({listener});
  Scene scene;
  scene.rootNodes = {emitter, stream};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  auto mediaClock = std::make_shared<MediaTimeSystem>();
  mediaClock->attach(pcm.get(), s.ctx);
  s.ctx.addSystem(mediaClock);
  s.clock->attach(listener.get(), s.ctx);
  s.sound->attach(emitter.get(), s.ctx);
  s.sound->attach(stream.get(), s.ctx);
  MFFloat captured;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &block) { captured = *block.samples; });
  s.step(0.0);
  s.sound->renderStreams(1, kRate, 1);
  CHECK(captured == MFFloat{0});

  s.step(1.0);
  for (float sample : {0.25f, 0.5f, 0.75f}) {
    MFFloat audible;
    s.sound->render(1, kRate, audible);
    s.sound->renderStreams(1, kRate, 1);
    REQUIRE(audible.size() == 1);
    // The classic mono panner places equal power in the two output channels.
    CHECK(audible.front() == doctest::Approx(sample * std::sqrt(0.5f)));
    CHECK(captured == audible);
  }
}

TEST_CASE("Recorded listener Doppler follows viewpoint motion and resets on a viewpoint bind") {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(900.0f);
  auto source = std::make_shared<SpatialSound>();
  source->setLocation({0, 0, -100});
  source->setRolloffFactor(0);
  source->setChildren({osc});
  auto near = std::make_shared<Viewpoint>();
  near->setPosition({0, 0, 0});
  auto far = std::make_shared<Viewpoint>();
  far->setPosition({0, 0, 50});
  auto listener = std::make_shared<ListenerPointSource>();
  listener->setTrackCurrentView(true);
  listener->setDopplerEnabled(true);
  auto stream = std::make_shared<StreamAudioDestination>();
  stream->setChildren({listener});

  Scene scene;
  scene.rootNodes = {near, far, source, stream};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  s.ctx.addSystem(attachViewpointBind(s.ctx));
  s.clock->attach(osc.get(), s.ctx);
  s.clock->attach(listener.get(), s.ctx);
  s.sound->attach(source.get(), s.ctx);
  s.sound->attach(stream.get(), s.ctx);
  MFFloat captured;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &out) { captured = *out.samples; });
  auto render = [&](double now) {
    s.step(now);
    s.sound->renderStreams(4800, kRate, 1);
    REQUIRE(captured.size() == 4800);
  };
  auto strength = [&](double hz) { return x3d::test::goertzel(captured, hz, kRate); };

  render(0);
  CHECK(s.ctx.boundViewpoint() == near.get());
  CHECK(strength(900) > 0.45);
  REQUIRE(s.ctx.postEvent(near.get(), "position", SFVec3f{0, 0, -34.3f}) == FieldWriteResult::Ok);
  render(1);
  CHECK(strength(990) > 0.45);
  CHECK(strength(900) < 0.01);
  REQUIRE(s.ctx.postEvent(far.get(), "set_bind", SFBool{true}) == FieldWriteResult::Ok);
  render(2);
  CHECK(s.ctx.boundViewpoint() == far.get());
  CHECK(strength(900) > 0.45);
  CHECK(strength(990) < 0.01);
  REQUIRE(s.ctx.postEvent(far.get(), "position", SFVec3f{0, 0, 15.7f}) == FieldWriteResult::Ok);
  render(3);
  CHECK(strength(990) > 0.45);
}

TEST_CASE("Listener capture mixes each traversed placement of a shared emitter") {
  auto pcm = std::make_shared<BufferAudioSource>();
  pcm->setBuffer({0.125f, 0.25f, 0.375f, 0.5f});
  pcm->setSampleRate(kRate);
  pcm->setLoop(true);
  SFNode emitter;
  SUBCASE("classic Sound") {
    auto classic = std::make_shared<Sound>();
    classic->setMinBack(5);
    classic->setMinFront(5);
    classic->setChildren({pcm});
    emitter = classic;
  }
  SUBCASE("SpatialSound") {
    auto spatial = std::make_shared<SpatialSound>();
    spatial->setRolloffFactor(0);
    spatial->setChildren({pcm});
    emitter = spatial;
  }
  auto left = std::make_shared<Transform>();
  left->setTranslation({-4, 0, 0});
  left->setChildren({emitter});
  auto right = std::make_shared<Transform>();
  right->setTranslation({4, 0, 0});
  right->setChildren({emitter});
  auto gate = std::make_shared<Switch>();
  gate->setChildren({right});
  gate->setWhichChoice(0);
  auto listener = std::make_shared<ListenerPointSource>();
  listener->setGain(0.5f);
  auto stream = std::make_shared<StreamAudioDestination>();
  stream->setChildren({listener});

  Scene scene;
  scene.rootNodes = {left, gate, stream};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  auto mediaClock = std::make_shared<MediaTimeSystem>();
  mediaClock->attach(pcm.get(), s.ctx);
  s.ctx.addSystem(mediaClock);
  s.clock->attach(listener.get(), s.ctx);
  s.sound->attach(emitter.get(), s.ctx);
  s.sound->attach(stream.get(), s.ctx);
  MFFloat captured;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &out) { captured = *out.samples; });
  auto render = [&](double now, float leftLevel, float rightLevel) {
    s.step(now);
    s.sound->renderStreams(1, kRate);
    REQUIRE(captured.size() == 2);
    CHECK(captured[0] == doctest::Approx(leftLevel));
    CHECK(captured[1] == doctest::Approx(rightLevel));
  };

  render(0, 0.0625f, 0.0625f);
  REQUIRE(s.ctx.postEvent(gate.get(), "whichChoice", SFInt32{-1}) == FieldWriteResult::Ok);
  render(1, 0.125f, 0);
  REQUIRE(s.ctx.postEvent(gate.get(), "whichChoice", SFInt32{0}) == FieldWriteResult::Ok);
  render(2, 0.1875f, 0.1875f);
}

TEST_CASE("Audible output mixes each traversed placement of a shared emitter") {
  auto pcm = std::make_shared<BufferAudioSource>();
  pcm->setBuffer({0.125f, 0.25f, 0.375f, 0.5f});
  pcm->setSampleRate(kRate);
  pcm->setLoop(true);
  SFNode emitter;
  SUBCASE("classic Sound") {
    auto classic = std::make_shared<Sound>();
    classic->setMinBack(5);
    classic->setMinFront(5);
    classic->setChildren({pcm});
    emitter = classic;
  }
  SUBCASE("SpatialSound") {
    auto spatial = std::make_shared<SpatialSound>();
    spatial->setRolloffFactor(0);
    spatial->setChildren({pcm});
    emitter = spatial;
  }
  auto left = std::make_shared<Transform>();
  left->setTranslation({-4, 0, 0});
  left->setChildren({emitter});
  auto right = std::make_shared<Transform>();
  right->setTranslation({4, 0, 0});
  right->setChildren({emitter});
  auto gate = std::make_shared<Switch>();
  gate->setChildren({right});
  gate->setWhichChoice(0);
  auto leftGate = std::make_shared<Switch>();
  leftGate->setChildren({left});
  leftGate->setWhichChoice(0);
  Scene scene;
  scene.rootNodes = {leftGate, gate};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  s.ctx.setViewerWorldPose(Mat4::identity());
  auto mediaClock = std::make_shared<MediaTimeSystem>();
  mediaClock->attach(pcm.get(), s.ctx);
  s.ctx.addSystem(mediaClock);
  s.sound->attach(emitter.get(), s.ctx);
  s.sound->setMaxVoices(1);
  REQUIRE(s.sound->destinationCount() == 1);

  MFFloat captured;
  auto render = [&](double now, float leftLevel, float rightLevel) {
    s.step(now);
    REQUIRE(s.sound->voices().size() == 1);
    CHECK(s.sound->voices().front().playing);
    s.sound->renderStereo(1, kRate, captured);
    REQUIRE(captured.size() == 2);
    CHECK(captured[0] == doctest::Approx(leftLevel));
    CHECK(captured[1] == doctest::Approx(rightLevel));
  };

  render(0, 0.125f, 0.125f);
  REQUIRE(s.ctx.postEvent(gate.get(), "whichChoice", SFInt32{-1}) == FieldWriteResult::Ok);
  render(1, 0.25f, 0);
  REQUIRE(s.ctx.postEvent(gate.get(), "whichChoice", SFInt32{0}) == FieldWriteResult::Ok);
  render(2, 0.375f, 0.375f);
  REQUIRE(s.ctx.postEvent(leftGate.get(), "whichChoice", SFInt32{-1}) == FieldWriteResult::Ok);
  render(3, 0, 0.5f);
  REQUIRE(s.ctx.postEvent(leftGate.get(), "whichChoice", SFInt32{0}) == FieldWriteResult::Ok);
  render(4, 0.125f, 0.125f);
}

TEST_CASE("Listener recordings isolate placements of one SpatialSound across layers") {
  auto pcm = std::make_shared<BufferAudioSource>();
  pcm->setBuffer({0.25f});
  pcm->setSampleRate(kRate);
  pcm->setLoop(true);
  auto emitter = std::make_shared<SpatialSound>();
  emitter->setRolloffFactor(0);
  emitter->setChildren({pcm});

  auto layers = std::make_shared<LayerSet>();
  MFNode entries;
  std::vector<std::shared_ptr<ListenerPointSource>> listeners;
  std::vector<std::shared_ptr<StreamAudioDestination>> streams;
  for (const float position : {-4.0f, 4.0f}) {
    auto placement = std::make_shared<Transform>();
    placement->setTranslation({position, 0, 0});
    placement->setChildren({emitter});
    auto listener = std::make_shared<ListenerPointSource>();
    auto stream = std::make_shared<StreamAudioDestination>();
    stream->setChildren({listener});
    auto layer = std::make_shared<Layer>();
    layer->setChildren({placement, stream});
    entries.push_back(layer);
    listeners.push_back(listener);
    streams.push_back(stream);
  }
  layers->setLayers(entries);
  layers->setOrder({1, 2});

  Scene scene;
  scene.rootNodes = {layers};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  auto mediaClock = std::make_shared<MediaTimeSystem>();
  mediaClock->attach(pcm.get(), s.ctx);
  s.ctx.addSystem(mediaClock);
  for (const auto &listener : listeners) s.clock->attach(listener.get(), s.ctx);
  s.sound->attach(emitter.get(), s.ctx);
  for (const auto &stream : streams) s.sound->attach(stream.get(), s.ctx);
  std::vector<MFFloat> captured;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &out) { captured.push_back(*out.samples); });
  s.step(0);
  std::vector<MFFloat> audible;
  s.sound->renderAllDestinations(1, kRate, 2, audible);
  REQUIRE(captured.size() == 2);
  REQUIRE(captured[0].size() == 2);
  REQUIRE(captured[1].size() == 2);
  CHECK(captured[0][0] == doctest::Approx(0.25f));
  CHECK(captured[0][1] == doctest::Approx(0));
  CHECK(captured[1][0] == doctest::Approx(0));
  CHECK(captured[1][1] == doctest::Approx(0.25f));
  REQUIRE(audible.size() == 1);
  REQUIRE(audible[0].size() == 2);
  CHECK(audible[0][0] == doctest::Approx(0.25f));
  CHECK(audible[0][1] == doctest::Approx(0.25f));

  listeners[1]->setPosition({8, 0, 0});
  captured.clear();
  s.step(1);
  s.sound->renderAllDestinations(1, kRate, 2, audible);
  REQUIRE(captured.size() == 2);
  REQUIRE(captured[1].size() == 2);
  CHECK(captured[1][0] == doctest::Approx(0.25f));
  CHECK(captured[1][1] == doctest::Approx(0));
  REQUIRE(audible.size() == 1);
  REQUIRE(audible[0].size() == 2);
  CHECK(audible[0][0] == doctest::Approx(0.5f));
  CHECK(audible[0][1] == doctest::Approx(0));
}

TEST_CASE("Listener capture includes a SpatialSound enrolled through an audio destination") {
  auto pcm = std::make_shared<BufferAudioSource>();
  pcm->setBuffer({0.25f});
  pcm->setSampleRate(kRate);
  pcm->setLoop(true);
  auto spatial = std::make_shared<SpatialSound>();
  spatial->setRolloffFactor(0);
  spatial->setLocation({4, 0, 0});
  spatial->setChildren({pcm});
  auto audible = std::make_shared<AudioDestination>();
  audible->setChildren({spatial});
  auto listener = std::make_shared<ListenerPointSource>();
  auto stream = std::make_shared<StreamAudioDestination>();
  stream->setChildren({listener});
  Scene scene;
  scene.rootNodes = {audible, stream};
  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  auto mediaClock = std::make_shared<MediaTimeSystem>();
  mediaClock->attach(pcm.get(), s.ctx);
  s.ctx.addSystem(mediaClock);
  s.clock->attach(listener.get(), s.ctx);
  s.sound->attach(audible.get(), s.ctx);
  s.sound->attach(stream.get(), s.ctx);

  MFFloat captured;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &out) { captured = *out.samples; });
  s.step(0);
  s.sound->renderStreams(1, kRate);
  REQUIRE(captured.size() == 2);
  CHECK(captured[0] == doctest::Approx(0));
  CHECK(captured[1] == doctest::Approx(0.25f));
}

TEST_CASE("StreamAudioDestination renders to the host sink") {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(1000.0f);
  auto dest = std::make_shared<StreamAudioDestination>();
  dest->setStreamIdentifier(MFString{"outbound"});
  dest->setMediaDeviceID("recorder");
  dest->setChildren(MFNode{asNode(osc)});

  LiveScene s;
  s.clock->attach(osc.get(), s.ctx);
  s.sound->attach(dest.get(), s.ctx);
  CHECK(s.sound->destinationCount() == 0);
  CHECK(s.sound->streamDestinationCount() == 1);

  int blocks = 0;
  int channels = 2;
  double energy = 0.0;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &o) {
    ++blocks;
    CHECK(o.node == dest.get());
    CHECK(*o.streamIdentifier == MFString{"outbound"});
    CHECK(*o.mediaDeviceID == "recorder");
    CHECK(o.channels == channels);
    CHECK(o.frames == kFrames);
    CHECK(o.sampleRate == kRate);
    REQUIRE(o.samples->size() == std::size_t(kFrames) * channels);
    for (float x : *o.samples) energy += double(x) * x;
  });
  s.step(0.0);
  s.step(0.1);
  CHECK_FALSE(dest->getIsActive());
  s.sound->renderStreams(kFrames, kRate);
  CHECK(blocks == 1);
  CHECK(energy > 1.0);
  s.step(0.2);
  CHECK(dest->getIsActive());

  // Disabled: silent, and inactive.
  dest->setEnabled(false);
  s.step(0.3);
  energy = 0.0;
  channels = 1;
  s.sound->renderStreams(kFrames, kRate, 1);
  CHECK(energy == 0.0);
  s.step(0.4);
  CHECK_FALSE(dest->getIsActive());

  // Not rendered since the last update: inactive.
  dest->setEnabled(true);
  channels = 2;
  s.step(0.5);
  s.sound->renderStreams(kFrames, kRate);
  s.step(0.6);
  CHECK(dest->getIsActive());
  s.step(0.7);
  CHECK_FALSE(dest->getIsActive());

  s.sound->detach(dest.get(), s.ctx);
  CHECK(s.sound->streamDestinationCount() == 0);
}

TEST_CASE("Live audio adapter follows stream width and scene attachment") {
  auto source = std::make_shared<StreamAudioSource>();
  source->setStreamIdentifier(MFString{"remote-a", "remote-b"});
  auto destination = std::make_shared<StreamAudioDestination>();
  destination->setStreamIdentifier(MFString{"local-track"});
  destination->setMediaDeviceID("first-sink");
  destination->setChildren(MFNode{source});
  auto group = std::make_shared<Group>();
  group->setChildren(MFNode{destination});
  auto widthObserver = std::make_shared<Switch>();
  Scene scene;
  scene.rootNodes = {group, widthObserver};

  LiveScene s;
  s.ctx.buildSceneGraph(scene);
  s.ctx.addSystem(s.sound);
  s.ctx.addRoute({source.get(), "channelCount"}, {widthObserver.get(), "whichChoice"});
  CHECK(s.ctx.writeField(source.get(), "channelCount", SFInt32{5}) == FieldWriteResult::NotWritable);
  std::vector<MFString> opened;
  std::weak_ptr<int> latestInput;
  s.sound->setAudioInputOpener([&](const AudioStreamRequest &request) -> AudioInputCallback {
    CHECK(request.kind == AudioStreamRequest::Kind::Stream);
    CHECK(request.node == source.get());
    opened.push_back(request.streamIdentifier);
    if (request.streamIdentifier == MFString{"unavailable"}) return {};
    const auto input = std::make_shared<int>(request.streamIdentifier == MFString{"remote-mono"} ? 1 : 2);
    latestInput = input;
    return [input](int frames, float, std::vector<float> &out) {
      for (int frame = 0; frame < frames; ++frame) {
        out.push_back(0.5f);
        if (*input == 2) out.push_back(-0.25f);
      }
      return *input;
    };
  });
  MFString identifier;
  std::string device;
  std::vector<float> samples;
  int blocks = 0;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &block) {
    CHECK(block.node == destination.get());
    CHECK(block.channels == 2);
    identifier = *block.streamIdentifier;
    device = *block.mediaDeviceID;
    samples = *block.samples;
    ++blocks;
  });
  s.clock->attach(source.get(), s.ctx);
  s.sound->attach(destination.get(), s.ctx);
  s.step(0.0);
  s.sound->renderStreams(1, kRate);
  s.step(0.1);
  CHECK(opened == std::vector<MFString>{{"remote-a", "remote-b"}});
  CHECK(identifier == MFString{"local-track"});
  CHECK(device == "first-sink");
  CHECK(samples == std::vector<float>{0.5f, -0.25f});
  CHECK(source->getChannelCount() == 2);
  CHECK(widthObserver->getWhichChoice() == 2);
  CHECK(destination->getChannelCount() == 2);

  const auto firstInput = latestInput;
  REQUIRE(s.ctx.writeField(source.get(), "streamIdentifier", MFString{"remote-mono"}) == FieldWriteResult::Ok);
  REQUIRE(s.ctx.writeField(destination.get(), "streamIdentifier", MFString{"alternate-track"}) == FieldWriteResult::Ok);
  REQUIRE(s.ctx.writeField(destination.get(), "mediaDeviceID", SFString{"second-sink"}) == FieldWriteResult::Ok);
  s.step(0.2);
  CHECK(firstInput.expired());
  s.sound->renderStreams(1, kRate);
  s.step(0.3);
  CHECK(identifier == MFString{"alternate-track"});
  CHECK(device == "second-sink");
  CHECK(samples == std::vector<float>{0.5f, 0.5f});
  CHECK(source->getChannelCount() == 1);
  CHECK(widthObserver->getWhichChoice() == 1);
  CHECK(destination->getChannelCount() == 1);

  REQUIRE(s.ctx.writeField(source.get(), "streamIdentifier", MFString{"unavailable"}) == FieldWriteResult::Ok);
  s.step(0.4);
  CHECK(latestInput.expired());
  s.sound->renderStreams(1, kRate);
  s.step(0.5);
  CHECK(samples == std::vector<float>{0.0f, 0.0f});
  CHECK(source->getChannelCount() == 0);
  CHECK(widthObserver->getWhichChoice() == 0);

  REQUIRE(s.ctx.writeField(source.get(), "streamIdentifier", MFString{"remote-a"}) == FieldWriteResult::Ok);
  s.step(0.6);
  REQUIRE_FALSE(latestInput.expired());
  const auto attachedInput = latestInput;
  const int priorBlocks = blocks;
  REQUIRE(s.ctx.writeField(group.get(), "children", MFNode{}) == FieldWriteResult::Ok);
  s.step(0.7);
  CHECK(attachedInput.expired());
  CHECK(s.sound->streamDestinationCount() == 0);
  s.sound->renderStreams(1, kRate);
  CHECK(blocks == priorBlocks);

  REQUIRE(s.ctx.writeField(group.get(), "children", MFNode{destination}) == FieldWriteResult::Ok);
  s.step(0.8);
  CHECK(s.sound->streamDestinationCount() == 1);
  CHECK_FALSE(latestInput.expired());
  s.sound->renderStreams(1, kRate);
  s.step(0.9);
  CHECK(blocks == priorBlocks + 1);
  CHECK(samples == std::vector<float>{0.5f, -0.25f});
  CHECK(source->getChannelCount() == 2);
}

TEST_CASE("AudioDestination reports enabled, isActive and its device") {
  auto osc = std::make_shared<OscillatorSource>();
  auto dest = std::make_shared<AudioDestination>();
  dest->setMediaDeviceID("speakers");
  dest->setChildren(MFNode{asNode(osc)});
  LiveScene s;
  s.clock->attach(osc.get(), s.ctx);
  s.sound->attach(dest.get(), s.ctx);
  CHECK(s.sound->mediaDeviceID(0) == "speakers");
  CHECK(s.sound->mediaDeviceID(1).empty());
  s.step(0.0);
  std::vector<float> out;
  s.sound->render(kFrames, kRate, out);
  s.step(0.1);
  CHECK(dest->getIsActive());
  dest->setEnabled(false);
  s.step(0.2);
  s.sound->render(kFrames, kRate, out);
  double energy = 0.0;
  for (float x : out) energy += double(x) * x;
  CHECK(energy == 0.0);
  s.step(0.3);
  CHECK_FALSE(dest->getIsActive());
}

namespace {
// Render a Buffer of the ramp 0..7 at its own rate, one sample per frame.
std::vector<float> renderRamp(float rate, bool loop, float loopStart, float loopEnd, int frames) {
  BuiltinDspBackend dsp;
  NodeParams bp;
  for (int i = 0; i < 8; ++i) bp.samples.push_back(float(i));
  bp.sampleRate = 8.0f;
  const auto buffer = dsp.createNode(NodeKind::Buffer, bp);
  const auto dest = dsp.createNode(NodeKind::Destination, {});
  dsp.connect(dest, buffer);
  dsp.setParam(buffer, Param::PlaybackState, 1.0f);
  dsp.setParam(buffer, Param::PlaybackRate, rate);
  dsp.setParam(buffer, Param::Loop, loop ? 1.0f : 0.0f);
  dsp.setParam(buffer, Param::LoopStart, loopStart);
  dsp.setParam(buffer, Param::LoopEnd, loopEnd);
  std::vector<float> out;
  dsp.render(dest, frames, 8.0f, out);
  return out;
}
} // namespace

TEST_CASE("Buffer loop region and reverse playback") {
  const auto region = renderRamp(1.0f, true, 0.25f, 0.75f, 12);
  CHECK(region == std::vector<float>{0, 1, 2, 3, 4, 5, 2, 3, 4, 5, 2, 3});
  // loopEnd 0 runs to the end; without loop the region is ignored.
  CHECK(renderRamp(1.0f, true, 0.5f, 0.0f, 10) == std::vector<float>{0, 1, 2, 3, 4, 5, 6, 7, 4, 5});
  CHECK(renderRamp(1.0f, false, 0.25f, 0.75f, 10) == std::vector<float>{0, 1, 2, 3, 4, 5, 6, 7, 0, 1});
  // An oversized end is clamped to the buffer end.
  CHECK(renderRamp(1.0f, true, 0.5f, 3.0f, 10) == std::vector<float>{0, 1, 2, 3, 4, 5, 6, 7, 4, 5});
  // A start beyond the end repeats the final playable sample.
  CHECK(renderRamp(1.0f, true, 2.0f, 0.0f, 10) == std::vector<float>{0, 1, 2, 3, 4, 5, 6, 7, 7, 7});
  // An empty region loops the whole buffer.
  CHECK(renderRamp(1.0f, true, 0.75f, 0.25f, 10) == std::vector<float>{0, 1, 2, 3, 4, 5, 6, 7, 0, 1});
  // A negative rate plays backwards and wraps to the end.
  CHECK(renderRamp(-1.0f, false, 0.0f, 0.0f, 5) == std::vector<float>{0, 7, 6, 5, 4});
  CHECK(renderRamp(-1.0f, true, 0.25f, 0.75f, 6) == std::vector<float>{0, 5, 4, 3, 2, 5});
}

TEST_CASE("BufferAudioSource switches between authored PCM and live URLs") {
  auto src = std::make_shared<BufferAudioSource>();
  src->setBuffer(MFFloat{0.125f});
  src->setSampleRate(1000.0f);
  src->setLoop(true);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{asNode(src)});
  X3DExecutionContext ctx;
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  MFString fetched;
  bool secondPending = true;
  sound.setAssetResolver([&](const std::string &url, extract::AssetKind) {
    fetched.push_back(url);
    if (url == "first.wav") return extract::AssetResult::makeReady({1});
    if (url == "second.wav" && secondPending) return extract::AssetResult::makePending();
    if (url == "second.wav") return extract::AssetResult::makeReady({2});
    return extract::AssetResult::makeFailed();
  });
  const auto decoder = [](const std::vector<std::uint8_t> &bytes) {
    return DecodedAudio{true, std::vector<float>(bytes.front() + 1, 0.25f * bytes.front()), 1000.0f};
  };
  sound.attach(dest.get(), ctx);
  src->emitIsActive(true);
  const auto pull = [&] {
    sound.update(0.0, ctx);
    ctx.process();
    std::vector<float> out;
    sound.render(1, 1000.0f, out);
    return mean(out);
  };
  src->setUrl(MFString{"first.wav"});
  CHECK(pull() == doctest::Approx(0.125f));
  CHECK(fetched.empty());
  src->setBuffer(MFFloat{});
  CHECK(pull() == doctest::Approx(0.0f));
  CHECK(fetched.empty());
  sound.setAudioDecoder(decoder);
  CHECK(pull() == doctest::Approx(0.25f));
  CHECK(src->getBufferLength() == 2);
  src->setUrl(MFString{"second.wav", "first.wav"});
  CHECK(pull() == doctest::Approx(0.0f));
  CHECK(src->getBufferLength() == 0);
  CHECK(fetched == MFString{"first.wav", "second.wav"});
  secondPending = false;
  CHECK(pull() == doctest::Approx(0.5f));
  CHECK(src->getBufferLength() == 3);
  src->setLoad(false);
  CHECK(pull() == doctest::Approx(0.0f));
  CHECK(src->getBufferDuration() == 0.0);
  CHECK(fetched.size() == 3);
  src->setLoad(true);
  CHECK(pull() == doctest::Approx(0.5f));
  src->setUrl(MFString{"unavailable.wav"});
  CHECK(pull() == doctest::Approx(0.0f));
  CHECK(pull() == doctest::Approx(0.0f));
  CHECK(fetched.size() == 5);
  src->setBuffer(MFFloat{0.75f});
  CHECK(pull() == doctest::Approx(0.75f));
  CHECK(src->getBufferLength() == 1);
}

TEST_CASE("BufferAudioSource reports length and loads its url") {
  SUBCASE("authored buffer") {
    auto src = std::make_shared<BufferAudioSource>();
    src->setNumberOfChannels(2);
    src->setSampleRate(4.0f);
    src->setBuffer(MFFloat{0, 0, 0.5f, 0.5f, -0.5f, -0.5f, 0.25f, 0.25f});
    auto dest = std::make_shared<AudioDestination>();
    dest->setChildren(MFNode{asNode(src)});
    X3DExecutionContext ctx;
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    sound.attach(dest.get(), ctx);
    ctx.process();
    CHECK(src->getLength() == 4);
    CHECK(src->getBufferlength() == 4);
    CHECK(src->getBufferLength() == 4);
  }
  SUBCASE("url asset") {
    auto src = std::make_shared<BufferAudioSource>();
    const MFString candidates{"throws.wav", "bad.wav", "missing-3.wav", "missing-4.wav",
                              "missing-5.wav", "missing-6.wav", "missing-7.wav", "missing-8.wav",
                              "missing-9.wav", "tone.wav"};
    src->setUrl(candidates);
    src->setLoad(false);
    src->setStartTime(1.0);
    src->setBufferDuration(0.5);
    src->setSampleRate(2000.0f); // URL playback uses the actual decoded rate.
    auto dest = std::make_shared<AudioDestination>();
    dest->setChildren(MFNode{asNode(src)});
    X3DExecutionContext ctx;
    auto media = std::make_shared<MediaTimeSystem>();
    media->attach(src.get(), ctx);
    ctx.addSystem(media);
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    MFString fetched;
    sound.setAssetResolver([&](const std::string &url, extract::AssetKind kind) {
      fetched.push_back(url);
      CHECK(kind == extract::AssetKind::Audio);
      if (url == "throws.wav") throw std::runtime_error("audio transport failed");
      if (url == "bad.wav") return extract::AssetResult::makeReady({0});
      return url == "tone.wav" ? extract::AssetResult::makeReady({1})
                               : extract::AssetResult::makeFailed();
    });
    sound.setAudioDecoder([](const std::vector<std::uint8_t> &bytes) {
      if (bytes == std::vector<std::uint8_t>{0}) return DecodedAudio{};
      DecodedAudio audio;
      audio.ok = true;
      audio.sampleRate = 1000.0f;
      audio.samples.assign(1000, 0.5f);
      return audio;
    });
    sound.attach(dest.get(), ctx);
    ctx.tick(0.0);
    sound.update(0.0, ctx);
    CHECK(fetched.empty());
    src->setLoad(true);
    ctx.tick(1.0);
    sound.update(1.0, ctx);
    ctx.process();
    CHECK(fetched == candidates);
    CHECK(src->getSampleRate() == 1000.0f);
    CHECK(src->getLength() == 1000);
    CHECK(src->getBufferLength() == 1000);
    CHECK(src->getBufferDuration() == doctest::Approx(1.0));
    ctx.tick(1.1);
    sound.update(1.1, ctx);
    CHECK(src->getIsActive());
    std::vector<float> out;
    sound.render(64, 1000.0f, out);
    CHECK(mean(out) == doctest::Approx(0.5f));
    ctx.tick(1.75);
    CHECK(src->getIsActive());
    ctx.tick(2.0);
    CHECK_FALSE(src->getIsActive());
  }
}

TEST_CASE("StreamAudioDestination stops feeding the host sink once detached from the scene") {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(1000.0f);
  auto dest = std::make_shared<StreamAudioDestination>();
  dest->setStreamIdentifier(MFString{"outbound"});
  dest->setChildren(MFNode{asNode(osc)});

  LiveScene s;
  s.clock->attach(osc.get(), s.ctx);
  s.sound->attach(dest.get(), s.ctx);
  CHECK(s.sound->streamDestinationCount() == 1);

  int blocks = 0;
  s.sound->setAudioOutputSink([&](const AudioStreamOutput &o) {
    CHECK(o.node == dest.get());
    ++blocks;
  });

  // While attached and active, each render emits one output block.
  s.step(0.0);
  s.step(0.1);
  CHECK_FALSE(dest->getIsActive());
  s.sound->renderStreams(kFrames, kRate);
  CHECK(blocks == 1);
  s.step(0.2);
  CHECK(dest->getIsActive());
  s.sound->renderStreams(kFrames, kRate);
  CHECK(blocks == 2);

  // Detach: the destination leaves the scene, so the feed must stop.
  s.sound->detach(dest.get(), s.ctx);
  CHECK(s.sound->streamDestinationCount() == 0);
  s.step(0.3);
  s.step(0.4);
  s.step(0.5);
  s.sound->renderStreams(kFrames, kRate);
  s.sound->renderStreams(kFrames, kRate);
  CHECK(blocks == 2); // no further output blocks for the detached destination
}
