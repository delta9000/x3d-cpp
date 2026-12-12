#include "AudioBackend.hpp"
#include "AudioStreams.hpp"
#include "MediaTimeSystem.hpp"
#include "ViewpointBindSystem.hpp"
#include "X3DScene.hpp"
#include "doctest/doctest.h"
#include "dsp_metrics.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/Layer.hpp"
#include "x3d/nodes/LayerSet.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"

#include <cmath>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_listener_capture");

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

TEST_SUITE_END();
