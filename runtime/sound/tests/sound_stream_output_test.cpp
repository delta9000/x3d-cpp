#include "AudioBackend.hpp"
#include "AudioStreams.hpp"
#include "X3DScene.hpp"
#include "doctest/doctest.h"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/Switch.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_stream_output");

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

TEST_SUITE_END();
