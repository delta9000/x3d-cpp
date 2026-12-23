// Classic Sound spatial gain, PCM mixing, and traversal.
#include "Attenuation.hpp"
#include "SoundSystem.hpp"
#include "WavDecoder.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "immersive_fixtures.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/Transform.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_classic");

TEST_CASE("Classic Sound applies squared gain to projected viewer azimuth") {
  auto source = std::make_shared<BufferAudioSource>();
  source->setBuffer(MFFloat{0.5f});
  source->setSampleRate(8000.0f);
  source->setLoop(true);
  auto classic = std::make_shared<Sound>();
  classic->setChildren(MFNode{source});
  classic->setMaxFront(3.0f);
  classic->setMaxBack(3.0f);
  classic->setIntensity(0.5f);
  auto spatial = std::make_shared<SpatialSound>();
  spatial->setChildren(MFNode{source});
  spatial->setReferenceDistance(3.0f);

  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.attach(classic.get(), ctx);
  sound.attach(spatial.get(), ctx);
  source->emitIsActive(true);

  auto check = [&](std::size_t destination, double left, double right) {
    sound.update(0.0, ctx);
    std::vector<float> out;
    sound.renderStereo(1, 8000.0f, out, destination);
    REQUIRE(out.size() == 2);
    CHECK(out[0] == doctest::Approx(left).epsilon(1e-5));
    CHECK(out[1] == doctest::Approx(right).epsilon(1e-5));
  };

  // All positions are at 2 m. Intensity and attenuation each contribute -10 dB.
  constexpr double level = 0.05;
  classic->setLocation(SFVec3f{0, 0, -2});
  check(0, 0.75 * level, 0.75 * level);
  classic->setLocation(SFVec3f{0, 0, 2});
  check(0, 0.75 * level, 0.75 * level);
  classic->setLocation(SFVec3f{-2, 0, 0});
  check(0, level, 0.0);
  classic->setLocation(SFVec3f{2, 0, 0});
  check(0, 0.0, level);
  classic->setLocation(SFVec3f{1, std::sqrt(2.0f), -1});
  check(0, 0.4375 * level, 0.9375 * level); // 45 degrees right, pan 0.75.
  classic->setLocation(SFVec3f{-1, std::sqrt(2.0f), 1});
  check(0, 0.9375 * level, 0.4375 * level); // 45 degrees left of the rear.
  classic->setLocation(SFVec3f{0, 2, 0});
  check(0, 0.75 * level, 0.75 * level);

  classic->setLocation(SFVec3f{0, 0, -2});
  ctx.setViewerWorldPose(Mat4::rotation(SFRotation{0, 1, 0, float(std::acos(0.0))}));
  check(0, 0.0, level);

  // SpatialSound uses its Web Audio equal-power path at the same centre pose.
  ctx.setViewerWorldPose(Mat4::identity());
  spatial->setLocation(SFVec3f{0, 0, -2});
  check(1, std::sqrt(0.125), std::sqrt(0.125));
}

TEST_CASE("Sound mixes media and graph inputs without losing stereo identity") {
  auto wav = pcmHeader(8000, 2, 2, 2);
  wav.insert(wav.end(), {0x00, 0x40, 0x00, 0xE0, 0x00, 0x40, 0x00, 0xE0});
  for (bool spatialize : {false, true}) {
    CAPTURE(spatialize);
    auto clip = std::make_shared<AudioClip>();
    clip->setUrl(MFString{"stereo.wav"});
    clip->setLoop(true);
    auto child = std::make_shared<BufferAudioSource>();
    child->setBuffer(MFFloat{0.125f});
    child->setSampleRate(8000.0f);
    child->setLoop(true);
    auto emitter = std::make_shared<Sound>();
    emitter->setSource(clip);
    emitter->setChildren(MFNode{child});
    emitter->setLocation(SFVec3f{0.6f, 0, -0.8f});
    emitter->setSpatializeUnchecked(spatialize);

    X3DExecutionContext ctx;
    ctx.setViewerWorldPose(Mat4::identity());
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    sound.setAssetResolver([&](const std::string &, extract::AssetKind) {
      return extract::AssetResult::makeReady(wav);
    });
    sound.setAudioDecoder(io::wav::makeWavDecoder());
    sound.attach(emitter.get(), ctx);
    CHECK(ctx.postPhysicalEvent(emitter.get(), "source", SFNode{child}) == FieldWriteResult::Filtered);
    clip->emitIsActive(true);
    child->emitIsActive(true);
    const double pan = 0.5 + std::atan2(0.6, 0.8) / std::acos(-1.0);
    const double leftPan = 1.0 - pan * pan;
    const double rightPan = 1.0 - (1.0 - pan) * (1.0 - pan);
    for (float intensity : {1.0f, 0.5f, 0.0f}) {
      CAPTURE(intensity);
      emitter->setIntensity(intensity);
      sound.update(0.0, ctx);
      std::vector<float> out;
      sound.renderStereo(2, 8000.0f, out);
      REQUIRE(out.size() == 4);
      const double gain = intensity == 0.0f ? 0.0 : std::pow(10.0, double(intensity) - 1.0);
      const double left = spatialize ? leftPan : 1.0;
      const double right = spatialize ? rightPan : 1.0;
      for (std::size_t i = 0; i < out.size(); i += 2) {
        CHECK(out[i] == doctest::Approx(0.625 * gain * left));
        CHECK(out[i + 1] == doctest::Approx(-0.125 * gain * right));
      }
    }

    emitter->setIntensity(1.0f);
    REQUIRE(ctx.postPhysicalEvent(emitter.get(), "source", SFNode{}) == FieldWriteResult::Ok);
    ctx.process();
    sound.update(0.0, ctx);
    std::vector<float> out;
    sound.renderStereo(1, 8000.0f, out);
    REQUIRE(out.size() == 2);
    const double center = std::sqrt(0.5);
    CHECK(out[0] == doctest::Approx(0.125 * (spatialize ? leftPan : center)));
    CHECK(out[1] == doctest::Approx(0.125 * (spatialize ? rightPan : center)));
  }
}

TEST_CASE("Sound keeps channels wider than stereo through distance attenuation") {
  auto source = std::make_shared<BufferAudioSource>();
  source->setBuffer(MFFloat{0.25f, 0.5f, -0.25f, -0.5f});
  source->setNumberOfChannels(4);
  source->setSampleRate(8000.0f);
  source->setLoop(true);
  auto emitter = std::make_shared<Sound>();
  emitter->setChildren(MFNode{source});
  emitter->setSpatializeUnchecked(false);
  emitter->setLocation(SFVec3f{5.5f, 0, 0});

  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.attach(emitter.get(), ctx);
  source->emitIsActive(true);
  sound.update(0.0, ctx);

  std::vector<float> out;
  sound.renderChannels(1, 8000.0f, 4, out);
  REQUIRE(out.size() == 4);
  const double gain = std::sqrt(0.1); // Halfway between the ellipsoids: -10 dB.
  CHECK(out[0] == doctest::Approx(0.25 * gain));
  CHECK(out[1] == doctest::Approx(0.5 * gain));
  CHECK(out[2] == doctest::Approx(-0.25 * gain));
  CHECK(out[3] == doctest::Approx(-0.5 * gain));
}

TEST_CASE("A spatialized Sound pans the stereo mix of a wide input") {
  const double half = std::sqrt(0.5);
  struct Wide {
    MFFloat frame;
    double left, right;
  };
  for (const auto &wide : {Wide{{0.25f, 0.5f, 0.5f, 0.25f}, 0.375, 0.375},
                           Wide{{0.25f, 0.125f, 0.5f, 1.0f, 0.25f, 0.5f}, 0.25 + 0.75 * half, 0.125 + half}}) {
    CAPTURE(wide.frame.size());
    auto source = std::make_shared<BufferAudioSource>();
    source->setBuffer(wide.frame);
    source->setNumberOfChannels(static_cast<int>(wide.frame.size()));
    source->setSampleRate(8000.0f);
    source->setLoop(true);
    auto emitter = std::make_shared<Sound>();
    emitter->setChildren(MFNode{source});
    emitter->setLocation(SFVec3f{0.6f, 0, -0.8f});

    X3DExecutionContext ctx;
    ctx.setViewerWorldPose(Mat4::identity());
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    sound.attach(emitter.get(), ctx);
    source->emitIsActive(true);
    sound.update(0.0, ctx);

    std::vector<float> out;
    sound.renderStereo(1, 8000.0f, out);
    REQUIRE(out.size() == 2);
    const double pan = 0.5 + std::atan2(0.6, 0.8) / std::acos(-1.0);
    CHECK(out[0] == doctest::Approx(wide.left * (1.0 - pan * pan)));
    CHECK(out[1] == doctest::Approx(wide.right * (1.0 - (1.0 - pan) * (1.0 - pan))));
  }
}

TEST_CASE("Sound measures asymmetric attenuation in its transformed ellipsoids") {
  auto source = std::make_shared<BufferAudioSource>();
  source->setBuffer(MFFloat{0.5f});
  source->setSampleRate(8000.0f);
  source->setLoop(true);
  auto emitter = std::make_shared<Sound>();
  emitter->setChildren(MFNode{source});
  emitter->setSpatializeUnchecked(false);
  emitter->setLocation(SFVec3f{1, 0, 0});
  emitter->setMinFront(2);
  emitter->setMinBack(1);
  emitter->setMaxFront(8);
  emitter->setMaxBack(4);
  auto rotated = std::make_shared<Transform>();
  rotated->setChildren(MFNode{emitter});
  auto parent = std::make_shared<Transform>();
  parent->setScale(SFVec3f{2, 1, 4});
  parent->setChildren(MFNode{rotated});
  Scene scene;
  scene.rootNodes = {parent};

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.attach(emitter.get(), ctx);
  source->emitIsActive(true);

  auto levelAt = [&](SFVec3f worldPosition) {
    ctx.setViewerWorldPose(Mat4::translation(worldPosition));
    sound.update(0.0, ctx);
    std::vector<float> out;
    sound.render(1, 8000.0f, out);
    REQUIRE(out.size() == 1);
    return out.front();
  };

  const float inside = levelAt({2, 0, 0});
  REQUIRE(inside > 0);
  const auto midpointGain = std::sqrt(0.1);
  CHECK(levelAt({2, 0, 8}) / inside == doctest::Approx(1.0));
  CHECK(levelAt({2, 0, 20}) / inside == doctest::Approx(midpointGain));
  CHECK(levelAt({2, 0, 32}) / inside == doctest::Approx(0.1));
  CHECK(levelAt({2, 0, 32.01f}) == 0);
  CHECK(levelAt({2, 0, -4}) / inside == doctest::Approx(1.0));
  CHECK(levelAt({2, 0, -16}) / inside == doctest::Approx(0.1));
  CHECK(levelAt({2, 0, -16.01f}) == 0);

  // The local ray (4, 0, 3) has distance 5 and cosine 0.6.
  // Its two ellipsoid reaches are 5/3 and 20/3 local units.
  CHECK(levelAt({10, 0, 12}) / inside == doctest::Approx(std::pow(10.0, -2.0 / 3.0)));

  // Exercise a second transformed frame and routed ellipsoid extents after attach.
  CHECK(ctx.writeField(parent.get(), "scale", SFVec3f{2, 1, 8}) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(emitter.get(), "maxFront", SFFloat{4}) == FieldWriteResult::Ok);
  CHECK(levelAt({2, 0, 32}) / inside == doctest::Approx(0.1));
  CHECK(levelAt({2, 0, 32.01f}) == 0);

  const auto rotationAngle = static_cast<float>(std::acos(-1.0) / 4);
  CHECK(ctx.writeField(rotated.get(), "rotation", SFRotation{0, 1, 0, rotationAngle}) == FieldWriteResult::Ok);
  // Local position (1, 0, 3), rotated by pi/4 then scaled by (2, 1, 8).
  const float diagonal = std::sqrt(0.5f);
  CHECK(levelAt({8 * diagonal, 0, 16 * diagonal}) / inside == doctest::Approx(midpointGain));
  CHECK(ctx.writeField(parent.get(), "scale", SFVec3f{2, 0, 8}) == FieldWriteResult::Ok);
  CHECK(levelAt({8 * diagonal, 0, 16 * diagonal}) == 0);
}

TEST_CASE("Sound handles zero and coincident ellipsoid radii") {
  auto p = x3d::test::ellipsoidParams(0.0f, false);
  p.minFront = p.minBack = p.maxBack = 0;
  p.maxFront = 8;
  CHECK(x3d::runtime::ellipsoidGain(p) == 1.0);
  p.listenerPosition[2] = 8;
  CHECK(x3d::runtime::ellipsoidGain(p) == doctest::Approx(0.1));
  p.listenerPosition[2] = 8.01f;
  CHECK(x3d::runtime::ellipsoidGain(p) == 0.0);
  p.listenerPosition[2] = -1;
  CHECK(x3d::runtime::ellipsoidGain(p) == 0.0);
  p.listenerPosition[0] = 1;
  p.listenerPosition[2] = 4;
  CHECK(x3d::runtime::ellipsoidGain(p) == 0.0);
  p.minFront = p.maxFront;
  p.listenerPosition[0] = 0;
  p.listenerPosition[2] = 8;
  CHECK(x3d::runtime::ellipsoidGain(p) == 1.0);
}

TEST_CASE("Sound resumes at continuous PCM phase after scene traversal changes") {
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"ramp.wav"});
  clip->setLoop(true);
  auto emitter = std::make_shared<Sound>();
  // Distinct stereo samples let the test read exact PCM without mono panning.
  emitter->setSpatializeUnchecked(false);
  emitter->setSource(clip);
  auto alternate = std::make_shared<Group>();
  auto selector = std::make_shared<Switch>();
  selector->setWhichChoice(0);
  selector->setChildren(MFNode{emitter, alternate});
  auto lod = std::make_shared<LOD>();
  lod->setRangeUnchecked(MFFloat{0.5f});
  lod->setChildren(MFNode{selector, alternate});
  auto group = std::make_shared<Group>();
  group->setChildren(MFNode{lod});
  auto use = std::make_shared<Transform>();
  use->setTranslation(SFVec3f{0, 0, 20});
  use->setChildren(MFNode{emitter});
  auto secondPlacement = std::make_shared<Switch>();
  secondPlacement->setChildren(MFNode{use});

  Scene scene;
  scene.rootNodes = {secondPlacement, group};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.setViewerWorldPose(Mat4::identity());
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.setAssetResolver([](const std::string &, extract::AssetKind) {
    return extract::AssetResult::makeReady({1});
  });
  sound.setAudioDecoder([](const std::vector<std::uint8_t> &) {
    return DecodedAudio{true, {0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f, 0.875f, 1.0f,
                               -0.125f, -0.25f, -0.375f, -0.5f, -0.625f, -0.75f, -0.875f, -1.0f}, 8000, 2};
  });
  sound.attach(emitter.get(), ctx);
  clip->emitIsActive(true);

  auto pull = [&](int frames) {
    sound.update(0.0, ctx);
    std::vector<float> out;
    sound.renderStereo(frames, 8000, out);
    return out;
  };
  CHECK(pull(1) == std::vector<float>{0.125f, -0.125f});

  REQUIRE(ctx.writeField(selector.get(), "whichChoice", SFInt32{-1}) == FieldWriteResult::Ok);
  CHECK(pull(2) == std::vector<float>(4, 0.0f));
  CHECK_FALSE(sound.voices().front().playing);
  REQUIRE(ctx.writeField(selector.get(), "whichChoice", SFInt32{0}) == FieldWriteResult::Ok);
  CHECK(pull(1) == std::vector<float>{0.5f, -0.5f});

  ctx.setViewerWorldPose(Mat4::translation({0, 0, 0.5f}));
  CHECK(pull(2) == std::vector<float>(4, 0.0f));
  CHECK_FALSE(sound.voices().front().playing);
  ctx.setViewerWorldPose(Mat4::identity());
  CHECK(pull(1) == std::vector<float>{0.875f, -0.875f});

  REQUIRE(ctx.writeField(group.get(), "visible", SFBool{false}) == FieldWriteResult::Ok);
  CHECK(pull(2) == std::vector<float>(4, 0.0f));
  REQUIRE(ctx.writeField(group.get(), "visible", SFBool{true}) == FieldWriteResult::Ok);
  CHECK(pull(1) == std::vector<float>{0.25f, -0.25f});

  REQUIRE(ctx.writeField(group.get(), "visible", SFBool{false}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(secondPlacement.get(), "whichChoice", SFInt32{0}) == FieldWriteResult::Ok);
  CHECK(pull(1) == std::vector<float>(2, 0.0f)); // Traversed, but beyond maxBack.
  REQUIRE(sound.voices().size() == 1);
  CHECK(sound.voices().front().playing);
  REQUIRE(ctx.writeField(use.get(), "translation", SFVec3f{0, 0, 1}) == FieldWriteResult::Ok);
  CHECK(pull(1) == std::vector<float>{0.5f, -0.5f});
}

TEST_CASE("shared immersive fixtures on the builtin DSP backend") {
  x3d::test::runImmersiveFixtures([] { return std::make_shared<BuiltinDspBackend>(); },
                                  [](bool ok, const char *msg) { CHECK_MESSAGE((ok), msg); });
}

TEST_SUITE_END();
