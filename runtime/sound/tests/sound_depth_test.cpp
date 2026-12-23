// §16 SpatialSound HRTF, processing-node tailTime, wide channel buses, live
// routing changes and WaveShaper oversampling.
#include "SoundSystem.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/ChannelSelector.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/Delay.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/WaveShaper.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test;

namespace {
constexpr float kRate = 48000.0f;

struct SoundScene {
  Scene scene;
  X3DExecutionContext ctx;
  std::shared_ptr<SoundSystem> sound =
      std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());

  explicit SoundScene(MFNode roots, ListenerPointSource *listener = nullptr) {
    scene.rootNodes = std::move(roots);
    ctx.buildSceneGraph(scene);
    attachStandardRuntime(scene, ctx);
    ctx.setViewerWorldPose(Mat4::identity()); // listener at the origin facing -Z
    sound->setListener(listener);
    for (const auto &root : scene.rootNodes) sound->attach(root.get(), ctx);
    ctx.addSystem(sound);
    ctx.tick(0.0);
  }

  std::vector<float> mono(int frames) {
    std::vector<float> out;
    sound->render(frames, kRate, out);
    return out;
  }

  std::vector<float> stereo(int frames) {
    std::vector<float> out;
    sound->renderStereo(frames, kRate, out);
    return out;
  }

  std::vector<float> wide(int frames, int channels) {
    std::vector<float> out;
    sound->renderChannels(frames, kRate, channels, out);
    return out;
  }
};

std::shared_ptr<OscillatorSource> oscillator(float frequency) {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(frequency);
  return osc;
}

std::shared_ptr<BufferAudioSource> buffer(MFFloat samples) {
  auto source = std::make_shared<BufferAudioSource>();
  source->setBuffer(std::move(samples));
  source->setSampleRate(kRate);
  source->setLoop(true);
  return source;
}

std::shared_ptr<AudioDestination> destination(MFNode inputs) {
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(std::move(inputs));
  return dest;
}

std::vector<float> channel(const std::vector<float> &frames, int width, int index) {
  std::vector<float> out;
  for (std::size_t i = static_cast<std::size_t>(index); i < frames.size(); i += width)
    out.push_back(frames[i]);
  return out;
}

// First sample whose magnitude reaches a tenth of the channel's peak.
std::size_t onset(const std::vector<float> &samples) {
  float peak = 0.0f;
  for (float s : samples) peak = std::max(peak, std::abs(s));
  for (std::size_t i = 0; i < samples.size(); ++i)
    if (std::abs(samples[i]) >= 0.1f * peak) return i;
  return samples.size();
}

std::vector<float> impulse(std::size_t length) {
  std::vector<float> click(length, 0.0f);
  click[0] = 1.0f;
  return click;
}

// A SpatialSound with HRTF at `location`, heard by a listener at the origin
// facing -Z.
struct HrtfRig {
  std::shared_ptr<SpatialSound> source = std::make_shared<SpatialSound>();
  std::shared_ptr<ListenerPointSource> listener = std::make_shared<ListenerPointSource>();

  HrtfRig(SFVec3f location, std::shared_ptr<X3DNode> input) {
    source->setChildren({std::move(input)});
    source->setLocation(location);
    source->setRolloffFactor(0);
    source->setEnableHRTF(true);
  }
};
} // namespace

TEST_CASE("SpatialSound pans mixed stereo with the Web Audio equal-power law") {
  auto stereo = buffer({0.5f, -0.25f});
  stereo->setNumberOfChannels(2);
  auto emitter = std::make_shared<SpatialSound>();
  emitter->setReferenceDistance(4);
  emitter->setChildren(MFNode{stereo, buffer({0.125f})});
  bool spatialize = true;
  SUBCASE("spatialize TRUE pans the stereo mix") {}
  SUBCASE("spatialize FALSE keeps each channel") { spatialize = false; }
  emitter->setSpatializeUnchecked(spatialize);
  SoundScene scene({emitter});
  double now = 0;
  const auto check = [&](SFVec3f location, double left, double right) {
    emitter->setLocation(location);
    scene.ctx.tick(++now);
    const auto out = scene.stereo(1);
    REQUIRE(out.size() == 2);
    CHECK(out[0] == doctest::Approx(left).epsilon(1e-5));
    CHECK(out[1] == doctest::Approx(right).epsilon(1e-5));
  };
  check({0, 0, -2}, 0.625, -0.125);
  if (spatialize) {
    const double half = std::sqrt(0.5);
    check({1, 2, -1}, 0.625 * half, -0.125 + 0.625 * half);
    check({-1, 2, 1}, 0.625 - 0.125 * half, -0.125 * half);
    check({2, 0, 0}, 0.0, 0.5);
    check({-2, 0, 0}, 0.5, 0.0);
  } else {
    check({2, 0, 0}, 0.625, -0.125);
  }
}

TEST_CASE("SpatialSound keeps wide channels while spatialize is FALSE") {
  const MFFloat frame{0.5f, 0.25f, -0.125f, 1.0f, 0.75f, -0.5f};
  auto source = buffer(frame);
  source->setNumberOfChannels(6);
  auto emitter = std::make_shared<SpatialSound>();
  emitter->setChildren(MFNode{source});
  emitter->setLocation(SFVec3f{1, 0, 0});
  emitter->setSpatializeUnchecked(false);
  SoundScene scene({emitter});
  std::vector<float> out;
  scene.sound->renderChannels(1, kRate, 6, out);
  CHECK(out == frame);
}

TEST_CASE("SpatialSound obeys distance caps and cone boundaries") {
  auto emitter = std::make_shared<SpatialSound>();
  emitter->setChildren(MFNode{buffer({0.5f})});
  emitter->setReferenceDistance(2.0f);
  emitter->setMaxDistance(10.0f);
  emitter->setRolloffFactor(0.5f);
  emitter->setSpatializeUnchecked(false);
  SoundScene scene({emitter});
  double now = 0;
  const auto levelAt = [&](SFVec3f viewer) {
    scene.ctx.setViewerWorldPose(Mat4::translation(viewer));
    scene.ctx.tick(++now);
    return rmsStereo(scene.stereo(1)) / (0.5 / std::sqrt(2.0));
  };
  using Model = x3d::core::DistanceModelChoices;
  struct DistanceCase {
    Model model;
    double atLimit;
  };
  for (const auto &test : {DistanceCase{Model::LINEAR, 0.5},
                           DistanceCase{Model::INVERSE, 1.0 / 3.0},
                           DistanceCase{Model::EXPONENTIAL, std::sqrt(0.2)}}) {
    CAPTURE(static_cast<int>(test.model));
    emitter->setDistanceModel(test.model);
    CHECK(levelAt({0, 0, 1}) == doctest::Approx(1.0));
    CHECK(levelAt({0, 0, 2}) == doctest::Approx(1.0));
    CHECK(levelAt({0, 0, 10}) == doctest::Approx(test.atLimit));
    CHECK(levelAt({0, 0, 20}) == doctest::Approx(test.atLimit));
  }

  emitter->setReferenceDistance(0.0f);
  for (const auto model : {Model::INVERSE, Model::EXPONENTIAL}) {
    emitter->setDistanceModel(model);
    CHECK(levelAt({0, 0, 0}) == 0.0);
    CHECK(levelAt({0, 0, 10}) == 0.0);
  }
  emitter->setDistanceModel(Model::LINEAR);
  CHECK(levelAt({0, 0, 0}) == doctest::Approx(1.0));

  emitter->setReferenceDistance(10.0f);
  CHECK(levelAt({0, 0, 9}) == doctest::Approx(1.0));
  CHECK(levelAt({0, 0, 10}) == doctest::Approx(0.5));
  emitter->setReferenceDistance(2.0f);
  emitter->setRolloffFactor(0.0f);
  emitter->setConeInnerAngle(float(std::acos(-1.0) / 3));
  emitter->setConeOuterAngle(float(2 * std::acos(-1.0) / 3));
  emitter->setConeOuterGain(0.25f);
  CHECK(levelAt({1, 0, std::sqrt(3.0f)}) == doctest::Approx(1.0)); // 30 degrees.
  CHECK(levelAt({1, 0, 1}) == doctest::Approx(0.625));             // 45 degrees.
  CHECK(levelAt({std::sqrt(3.0f), 0, 1}) == doctest::Approx(0.25)); // 60 degrees.
  CHECK(levelAt({2, 0, 0}) == doctest::Approx(0.25));
  emitter->setIntensity(0.5f);
  CHECK(levelAt({0, 0, 1}) == doctest::Approx(std::sqrt(0.1)));
  emitter->setIntensity(0.0f);
  CHECK(levelAt({0, 0, 1}) == 0.0);
}

TEST_CASE("SpatialSound HRTF delays and shadows the far ear") {
  SUBCASE("a source on the right reaches the right ear first") {
    HrtfRig rig({2, 0, 0}, buffer(impulse(4800)));
    SoundScene scene({rig.source, rig.listener}, rig.listener.get());
    const auto out = scene.stereo(4800);
    const auto left = channel(out, 2, 0), right = channel(out, 2, 1);
    // Woodworth ITD for a 0.0875 m head at 90 degrees: (a/c)(1 + pi/2).
    const double itd = 0.0875 / 343.0 * (1.0 + std::acos(-1.0) / 2.0) * kRate;
    CHECK(onset(right) <= 1);
    CHECK(static_cast<double>(onset(left)) == doctest::Approx(itd).epsilon(0.1));
  }
  SUBCASE("high frequencies are louder at the near ear, low ones are not") {
    auto treble = std::make_shared<HrtfRig>(SFVec3f{2, 0, 0}, oscillator(6000.0f));
    SoundScene high({treble->source, treble->listener}, treble->listener.get());
    high.stereo(4800);
    auto out = high.stereo(4800);
    CHECK(rmsR(out) > 4.0 * rmsL(out));
    auto bass = std::make_shared<HrtfRig>(SFVec3f{2, 0, 0}, oscillator(100.0f));
    SoundScene low({bass->source, bass->listener}, bass->listener.get());
    low.stereo(4800);
    out = low.stereo(4800);
    CHECK(rmsR(out) < 1.3 * rmsL(out));
    CHECK(rmsR(out) > rmsL(out));
  }
  SUBCASE("a source ahead is the same at both ears") {
    HrtfRig rig({0, 0, -2}, oscillator(3000.0f));
    SoundScene scene({rig.source, rig.listener}, rig.listener.get());
    const auto out = scene.stereo(4800);
    CHECK(rmsL(out) == doctest::Approx(rmsR(out)).epsilon(1e-6));
    CHECK(rmsL(out) > 0.1);
  }
  SUBCASE("interauralDistance scales the delay") {
    HrtfRig rig({2, 0, 0}, buffer(impulse(4800)));
    rig.listener->setInterauralDistance(0.35f);
    SoundScene scene({rig.source, rig.listener}, rig.listener.get());
    const auto left = channel(scene.stereo(4800), 2, 0);
    const double itd = 0.175 / 343.0 * (1.0 + std::acos(-1.0) / 2.0) * kRate;
    CHECK(static_cast<double>(onset(left)) == doctest::Approx(itd).epsilon(0.1));
  }
  SUBCASE("elevation changes the pinna echoes") {
    HrtfRig ahead({0, 0, -2}, buffer(impulse(4800)));
    SoundScene level({ahead.source, ahead.listener}, ahead.listener.get());
    const auto flat = level.stereo(64);
    HrtfRig above({0, 2, -0.01f}, buffer(impulse(4800)));
    SoundScene raised({above.source, above.listener}, above.listener.get());
    const auto high = raised.stereo(64);
    double difference = 0.0;
    for (std::size_t i = 0; i < flat.size(); ++i) difference += std::abs(flat[i] - high[i]);
    CHECK(difference > 0.1);
  }
  SUBCASE("turning HRTF back on starts without earlier audio") {
    MFFloat burst(8, 0.0f);
    std::fill(burst.begin(), burst.begin() + 4, 1.0f);
    auto input = buffer(burst);
    input->setLoop(false);
    HrtfRig rig({2, 0, 0}, input);
    rig.listener->setInterauralDistance(0.6f);
    SoundScene scene({rig.source, rig.listener}, rig.listener.get());
    scene.stereo(8); // the far ear has not heard it yet
    scene.ctx.postEvent(rig.source.get(), "enableHRTF", SFBool{false});
    scene.ctx.tick(1);
    scene.stereo(8);
    scene.ctx.postEvent(rig.source.get(), "enableHRTF", SFBool{true});
    scene.ctx.tick(2);
    CHECK(rmsStereo(scene.stereo(256)) == 0.0);
  }
  SUBCASE("turning HRTF off returns to equal-power panning") {
    HrtfRig rig({2, 0, 0}, buffer({1}));
    SoundScene scene({rig.source, rig.listener}, rig.listener.get());
    scene.ctx.postEvent(rig.source.get(), "enableHRTF", SFBool{false});
    scene.ctx.tick(1);
    const auto out = scene.stereo(4);
    CHECK(rmsR(out) == doctest::Approx(1.0));
    CHECK(rmsL(out) < 1e-6);
  }
}

TEST_CASE("A stopped processor rings out for its tailTime") {
  SUBCASE("a delay plays its buffered input after the stop") {
    auto delay = std::make_shared<Delay>();
    delay->setChildren({buffer({1})});
    delay->setDelayTime(0.01);
    delay->setTailTime(0.02);
    delay->setStopTime(1);
    SoundScene rig({destination({delay})});
    CHECK(rig.mono(960).back() == 1.0f);
    rig.ctx.tick(1);
    CHECK_FALSE(delay->getIsActive());
    const auto tail = rig.mono(960);
    CHECK(tail[0] == doctest::Approx(1.0));
    CHECK(tail[478] == doctest::Approx(1.0));
    CHECK(tail[481] == 0.0f);
  }
  SUBCASE("tail expiry is independent of stereo render block boundaries") {
    // A constant curve makes the duration visible even with silent input.
    auto shaper = std::make_shared<WaveShaper>();
    auto silence = buffer({0, 0});
    silence->setNumberOfChannels(2);
    shaper->setChildren({silence});
    shaper->setCurve({1, 1});
    shaper->setTailTime(1.0 / 128.0); // exactly 375 frames at 48 kHz
    shaper->setStopTime(1);
    SoundScene rig({destination({shaper})});
    rig.ctx.tick(1);

    MFFloat mixed;
    SUBCASE("one block spans the boundary") {
      mixed = rig.stereo(512);
    }
    SUBCASE("the boundary follows a short block") {
      mixed = rig.stereo(127);
      const auto second = rig.stereo(385);
      mixed.insert(mixed.end(), second.begin(), second.end());
    }

    MFFloat expected(512 * 2, 0.0f);
    std::fill_n(expected.begin(), 375 * 2, 1.0f);
    CHECK(mixed == expected);
    CHECK(rig.stereo(5) == MFFloat(10, 0.0f));
  }
  SUBCASE("a zero tail and a Gain stop at the edge") {
    auto delay = std::make_shared<Delay>();
    delay->setChildren({buffer({1})});
    delay->setDelayTime(0.01);
    delay->setStopTime(1);
    auto gain = std::make_shared<Gain>();
    gain->setChildren({buffer({1})});
    // Permissive document ingest may retain an invalid authored tail.
    gain->setTailTimeUnchecked(1);
    gain->setStopTime(1);
    SoundScene rig({destination({delay, gain})});
    rig.mono(960);
    rig.ctx.tick(1);
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
  }
  SUBCASE("a convolver keeps its history through the tail") {
    auto convolver = std::make_shared<Convolver>();
    convolver->setChildren({buffer({1, 0, 0, 0})});
    convolver->setBuffer({0, 0, 1});
    convolver->setTailTime(1);
    convolver->setStopTime(1);
    SoundScene rig({destination({convolver})});
    CHECK(rig.mono(4) == MFFloat{0, 0, 1, 0});
    rig.mono(2);
    rig.ctx.tick(1);
    CHECK(rig.mono(4) == MFFloat{1, 0, 0, 0});
  }
}

TEST_CASE("An active processor rings out when its input ends") {
  auto source = buffer({0, 0, 0});
  auto other = buffer({0});
  other->setStartTime(10);
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({source, other});
  auto shaper = std::make_shared<WaveShaper>();
  shaper->setChildren({merger});
  shaper->setCurve({1, 1});
  shaper->setTailTime(1.0 / 128.0); // 375 frames at 48 kHz
  SUBCASE("finite input ends within a render block") {
    source->setLoop(false);
    SoundScene rig({destination({shaper})});
    const auto out = rig.stereo(512);
    MFFloat expected(2 * 512, 0.0f);
    std::fill_n(expected.begin(), 2 * (3 + 375), 1.0f);
    CHECK(out == expected);
    CHECK(rig.stereo(8) == MFFloat(16, 0.0f));
    CHECK(shaper->getIsActive());
  }
  SUBCASE("a zero tail stops at the same boundary as the input") {
    source->setLoop(false);
    shaper->setTailTime(0);
    SoundScene rig({destination({shaper})});
    CHECK(rig.stereo(4) == MFFloat{1, 1, 1, 1, 1, 1, 0, 0});
    CHECK(rig.stereo(3) == MFFloat(6, 0.0f));
  }
  SUBCASE("silent PCM and another running input keep the processor fed") {
    source->setStopTime(2);
    other->setStartTime(1);
    other->setStopTime(3);
    SoundScene rig({destination({shaper})});
    CHECK(rig.stereo(512) == MFFloat(1024, 1.0f));
    rig.ctx.tick(1);
    rig.ctx.tick(2);
    CHECK_FALSE(source->getIsActive());
    CHECK(other->getIsActive());
    CHECK(rig.stereo(512) == MFFloat(1024, 1.0f));
    rig.ctx.tick(3);
    CHECK_FALSE(other->getIsActive());
    CHECK(rig.stereo(160) == MFFloat(320, 1.0f));
    rig.ctx.tick(3.5);
    MFFloat expected(2 * 256, 0.0f);
    std::fill_n(expected.begin(), 2 * (375 - 160), 1.0f);
    CHECK(rig.stereo(256) == expected);
    CHECK(rig.stereo(4) == MFFloat(8, 0.0f));
    CHECK(shaper->getIsActive());
  }
}

TEST_CASE("A downstream processor can ring out after an upstream tail") {
  auto source = buffer({1, 0});
  source->setLoop(false);
  auto first = std::make_shared<Convolver>();
  first->setChildren({source});
  first->setBuffer({0, 0, 0, 1});
  first->setTailTime(1.0 / 128.0);
  auto second = std::make_shared<Convolver>();
  second->setChildren({first});
  MFFloat impulse(380, 0.0f);
  impulse.back() = 1.0f;
  second->setBuffer(impulse);
  second->setTailTime(1.0 / 128.0);
  SoundScene rig({destination({second})});
  const auto pcm = rig.mono(768);
  MFFloat expected(768, 0.0f);
  expected[3 + 379] = 1.0f;
  REQUIRE(pcm.size() == expected.size());
  float error = 0.0f;
  for (std::size_t i = 0; i < pcm.size(); ++i)
    error = std::max(error, std::abs(pcm[i] - expected[i]));
  CHECK(error < 1e-5f);
}

TEST_CASE("Live linear gain preserves polarity and zero across audio node classes") {
  const auto source = buffer({0.25f});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({source});
  auto delay = std::make_shared<Delay>();
  delay->setChildren({selector});
  auto gain = std::make_shared<Gain>();
  gain->setChildren({delay});
  const auto dest = destination({gain});
  SoundScene rig({dest});
  CHECK(rig.mono(1) == MFFloat{0.25f});

  double time = 0;
  const MFNode stages{source, selector, delay, gain, dest};
  for (const auto &stage : stages) {
    CAPTURE(stage->nodeTypeName());
    for (const float value : {-2.0f, 0.0f, 1.0f}) {
      REQUIRE(rig.ctx.postEvent(stage.get(), "set_gain", SFFloat{value}) == FieldWriteResult::Ok);
      rig.ctx.tick(++time);
      CHECK(rig.mono(1) == MFFloat{0.25f * value});
    }
  }
}

TEST_CASE("AudioDestination enforces its live output channel capacity") {
  auto input = buffer({0.25f, 0.5f, -0.25f, 0.5f});
  input->setNumberOfChannels(4);
  auto dest = destination({input});
  dest->setMediaDeviceID("stereo");
  SoundScene rig({dest});

  // Default stereo hardware: quad folds into the stereo pair.
  CHECK(rig.wide(1, 4) == MFFloat{0, 0.5f, 0, 0});
  rig.ctx.tick(1);
  CHECK(dest->getChannelCount() == 2);
  CHECK(dest->getIsActive());
  CHECK(rig.sound->mediaDeviceID() == "stereo");

  CHECK(rig.ctx.postEvent(dest.get(), "set_maxChannelCount", SFInt32{4}) == FieldWriteResult::Ok);
  CHECK(rig.ctx.postEvent(dest.get(), "set_mediaDeviceID", SFString{"quad"}) == FieldWriteResult::Ok);
  rig.ctx.tick(2);
  CHECK(rig.sound->mediaDeviceID() == "quad");
  CHECK(rig.wide(1, 4) == MFFloat{0.25f, 0.5f, -0.25f, 0.5f});
  rig.ctx.tick(3);
  CHECK(dest->getChannelCount() == 4);

  CHECK(rig.ctx.postEvent(dest.get(), "set_maxChannelCount", SFInt32{1}) == FieldWriteResult::Ok);
  rig.ctx.tick(4);
  CHECK(rig.stereo(1) == MFFloat{0.25f, 0});
  rig.ctx.tick(5);
  CHECK(dest->getChannelCount() == 1);

  CHECK(rig.ctx.postEvent(dest.get(), "set_maxChannelCount", SFInt32{0}) == FieldWriteResult::Ok);
  rig.ctx.tick(6);
  CHECK(rig.mono(1) == MFFloat{0});
  CHECK(rig.wide(1, 4) == MFFloat(4, 0.0f));
  rig.ctx.tick(7);
  CHECK(dest->getChannelCount() == 0);
  CHECK_FALSE(dest->getIsActive());

  CHECK(rig.wide(1, 4) == MFFloat(4, 0.0f));
  dest->setMaxChannelCount(4);
  rig.ctx.tick(8);
  CHECK_FALSE(dest->getIsActive());
  CHECK(rig.wide(1, 4) == MFFloat{0.25f, 0.5f, -0.25f, 0.5f});
  rig.ctx.tick(9);
  CHECK(dest->getChannelCount() == 4);
  CHECK(dest->getIsActive());
}

TEST_CASE("Buses carry up to 32 channels") {
  const float tones[6] = {300, 500, 700, 900, 1100, 1300};
  auto merger = std::make_shared<ChannelMerger>();
  MFNode inputs;
  for (float f : tones) inputs.push_back(oscillator(f));
  merger->setChildren(inputs);

  SUBCASE("a six-input merger renders 5.1 and reports six channels") {
    auto dest = destination({merger});
    dest->setMaxChannelCount(6);
    SoundScene rig({dest});
    const auto out = rig.wide(4800, 6);
    REQUIRE(out.size() == 4800u * 6);
    for (int c = 0; c < 6; ++c) {
      CHECK(goertzel(channel(out, 6, c), tones[c], kRate) == doctest::Approx(1.0));
      CHECK(goertzel(channel(out, 6, c), tones[(c + 1) % 6], kRate) < 1e-4);
    }
    rig.ctx.tick(1);
    CHECK(merger->getChannelCount() == 6);
  }
  SUBCASE("5.1 down-mixes to stereo by the speaker rules") {
    SoundScene rig({destination({merger})});
    const auto out = rig.stereo(4800);
    const auto left = channel(out, 2, 0);
    CHECK(goertzel(left, tones[0], kRate) == doctest::Approx(1.0));
    CHECK(goertzel(left, tones[2], kRate) == doctest::Approx(std::sqrt(0.5)).epsilon(1e-3));
    CHECK(goertzel(left, tones[4], kRate) == doctest::Approx(std::sqrt(0.5)).epsilon(1e-3));
    CHECK(goertzel(left, tones[3], kRate) < 1e-4); // LFE is dropped
    CHECK(goertzel(left, tones[5], kRate) < 1e-4);
  }
  SUBCASE("a selector and splitter reach the sixth channel") {
    auto selector = std::make_shared<ChannelSelector>();
    selector->setChildren({merger});
    selector->setChannelSelection(5);
    auto splitter = std::make_shared<ChannelSplitter>();
    splitter->setChildren({merger});
    auto sixth = std::make_shared<Gain>();
    splitter->setOutputs({nullptr, nullptr, nullptr, nullptr, nullptr, sixth});
    SoundScene rig({destination({selector}), destination({sixth}), splitter});
    CHECK(goertzel(rig.mono(4800), tones[5], kRate) == doctest::Approx(1.0));
    std::vector<float> out;
    rig.sound->render(4800, kRate, out, 1);
    CHECK(goertzel(out, tones[5], kRate) == doctest::Approx(1.0));
  }
  SUBCASE("three channels mix discretely") {
    merger->setChildren({inputs[0], inputs[1], inputs[2]});
    auto dest = destination({merger});
    dest->setMaxChannelCount(4);
    SoundScene rig({dest});
    const auto out = rig.wide(4800, 4);
    CHECK(goertzel(channel(out, 4, 2), tones[2], kRate) == doctest::Approx(1.0));
    CHECK(rms(channel(out, 4, 3)) == 0.0);
    const auto stereo = rig.stereo(4800);
    CHECK(goertzel(channel(stereo, 2, 1), tones[1], kRate) == doctest::Approx(1.0));
    CHECK(goertzel(channel(stereo, 2, 1), tones[2], kRate) < 1e-4);
  }
}

TEST_CASE("Changing a routing list rewires the graph") {
  auto low = oscillator(400.0f);
  auto high = oscillator(900.0f);
  SUBCASE("children of a processor") {
    auto gain = std::make_shared<Gain>();
    gain->setChildren({low});
    SoundScene rig({destination({gain})});
    CHECK(goertzel(rig.mono(4800), 400.0, kRate) == doctest::Approx(1.0));
    rig.ctx.postEvent(gain.get(), "children", MFNode{high});
    rig.ctx.tick(1);
    const auto out = rig.mono(4800);
    CHECK(goertzel(out, 900.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(out, 400.0, kRate) < 1e-4);
    rig.ctx.postEvent(gain.get(), "children", MFNode{});
    rig.ctx.tick(2);
    CHECK(rms(rig.mono(480)) == 0.0);
  }
  SUBCASE("a destination's children and merger slots") {
    auto merger = std::make_shared<ChannelMerger>();
    merger->setChildren({low, nullptr});
    auto dest = destination({merger});
    SoundScene rig({dest});
    CHECK(rms(channel(rig.stereo(480), 2, 1)) == 0.0);
    rig.ctx.postEvent(merger.get(), "children", MFNode{nullptr, high});
    rig.ctx.tick(1);
    auto out = rig.stereo(4800);
    CHECK(rmsL(out) == 0.0);
    CHECK(goertzel(channel(out, 2, 1), 900.0, kRate) == doctest::Approx(1.0));
    rig.ctx.postEvent(dest.get(), "children", MFNode{low});
    rig.ctx.tick(2);
    out = rig.stereo(4800);
    CHECK(goertzel(channel(out, 2, 1), 400.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(channel(out, 2, 1), 900.0, kRate) < 1e-4);
  }
  SUBCASE("splitter outputs, and a receiver keeps its tap when its children change") {
    auto merger = std::make_shared<ChannelMerger>();
    merger->setChildren({low, high});
    auto splitter = std::make_shared<ChannelSplitter>();
    splitter->setChildren({merger});
    auto receiver = std::make_shared<Gain>();
    splitter->setOutputs({receiver});
    SoundScene rig({destination({receiver}), splitter});
    CHECK(goertzel(rig.mono(4800), 400.0, kRate) == doctest::Approx(1.0));
    rig.ctx.postEvent(splitter.get(), "outputs", MFNode{nullptr, receiver});
    rig.ctx.tick(1);
    auto out = rig.mono(4800);
    CHECK(goertzel(out, 900.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(out, 400.0, kRate) < 1e-4);
    rig.ctx.postEvent(receiver.get(), "children", MFNode{oscillator(1500.0f)});
    rig.ctx.tick(2);
    out = rig.mono(4800);
    CHECK(goertzel(out, 900.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(out, 1500.0, kRate) == doctest::Approx(1.0));
  }
  SUBCASE("a Sound's graph inputs") {
    auto sound = std::make_shared<Sound>();
    sound->setChildren(MFNode{low});
    sound->setSpatializeUnchecked(false);
    SoundScene rig({sound});
    CHECK(goertzel(rig.mono(4800), 400.0, kRate) > 0.5);
    rig.ctx.postEvent(sound.get(), "children", MFNode{high});
    rig.ctx.tick(1);
    const auto out = rig.mono(4800);
    CHECK(goertzel(out, 900.0, kRate) > 0.5);
    CHECK(goertzel(out, 400.0, kRate) < 1e-4);
  }
}

TEST_CASE("WaveShaper oversampling suppresses aliasing") {
  // x^3 = (3/4) sin x - (1/4) sin 3x: a 15 kHz tone makes 45 kHz, which
  // aliases to 3 kHz at 48 kHz unless the curve runs oversampled.
  MFFloat cubic;
  for (int i = 0; i <= 4096; ++i) {
    const double x = -1.0 + 2.0 * i / 4096.0;
    cubic.push_back(static_cast<float>(x * x * x));
  }
  const auto measure = [&](WaveShaperOversampleChoices oversample) {
    auto shaper = std::make_shared<WaveShaper>();
    shaper->setChildren({oscillator(15000.0f)});
    shaper->setCurve(cubic);
    shaper->setOversample(oversample);
    SoundScene rig({destination({shaper})});
    rig.mono(4800); // past the filter latency
    const auto out = rig.mono(4800);
    return std::pair{goertzel(out, 15000.0, kRate), goertzel(out, 3000.0, kRate)};
  };
  const auto [plainTone, plainAlias] = measure(WaveShaperOversampleChoices::NONE);
  CHECK(plainTone == doctest::Approx(0.75).epsilon(0.01));
  CHECK(plainAlias == doctest::Approx(0.25).epsilon(0.01));
  for (auto factor : {WaveShaperOversampleChoices::_2X, WaveShaperOversampleChoices::_4X}) {
    const auto [tone, alias] = measure(factor);
    CHECK(tone == doctest::Approx(0.75).epsilon(0.02));
    CHECK(alias < 0.005);
  }
}

TEST_CASE("Oversampling follows a live field change") {
  auto shaper = std::make_shared<WaveShaper>();
  shaper->setChildren({buffer({0.5f})});
  shaper->setCurve({-1, 1});
  SoundScene rig({destination({shaper})});
  CHECK(rig.mono(4) == MFFloat(4, 0.5f));
  rig.ctx.postEvent(shaper.get(), "oversample", WaveShaperOversampleChoices::_4X);
  rig.ctx.tick(1);
  rig.mono(64);
  const auto out = rig.mono(4);
  for (float s : out) CHECK(s == doctest::Approx(0.5f).epsilon(1e-4));
}

TEST_CASE("WaveShaper updates routed curves on a stereo graph in each oversampling mode") {
  auto source = buffer({0.5f, -0.25f});
  source->setNumberOfChannels(2);
  auto shaper = std::make_shared<WaveShaper>();
  shaper->setChildren({source});
  shaper->setGain(0.5f);
  shaper->setCurve({-1, 1});
  SoundScene rig({destination({shaper})});

  double now = 0;
  const auto checkPcm = [&](float left, float right, bool settle) {
    rig.ctx.tick(++now);
    if (settle) rig.stereo(128);
    const auto out = rig.stereo(1);
    REQUIRE(out.size() == 2);
    CHECK(out[0] == doctest::Approx(left).epsilon(1e-4));
    CHECK(out[1] == doctest::Approx(right).epsilon(1e-4));
  };
  checkPcm(0.25f, -0.125f, false);
  for (auto mode : {WaveShaperOversampleChoices::NONE, WaveShaperOversampleChoices::_2X,
                    WaveShaperOversampleChoices::_4X}) {
    CAPTURE(static_cast<int>(mode));
    CHECK(rig.ctx.postEvent(shaper.get(), "set_oversample", mode) == FieldWriteResult::Ok);
    CHECK(rig.ctx.postEvent(shaper.get(), "set_curve", MFFloat{1, -1}) == FieldWriteResult::Ok);
    checkPcm(-0.25f, 0.125f, true);
    CHECK(shaper->getOversample() == mode);
    CHECK(shaper->getCurve() == MFFloat{1, -1});
    CHECK(shaper->getChannelCount() == 2);

    // Empty curves bypass shaping and retain the active node's gain.
    CHECK(rig.ctx.postEvent(shaper.get(), "set_curve", MFFloat{}) == FieldWriteResult::Ok);
    checkPcm(0.25f, -0.125f, false);
  }
  // Entering the same oversampling mode after bypass cannot replay its old PCM.
  shaper->setCurve({1, 1});
  checkPcm(0.5f, 0.5f, true);
  shaper->setCurve({});
  checkPcm(0.25f, -0.125f, false);
  shaper->setCurve({0, 0});
  checkPcm(0.0f, 0.0f, false);

  CHECK(rig.ctx.postEvent(shaper.get(), "enabled", SFBool{false}) == FieldWriteResult::Ok);
  checkPcm(0.5f, -0.25f, false);
}

TEST_CASE("A live input wider than stereo keeps its channels") {
  BuiltinDspBackend dsp;
  NodeParams params;
  params.input = [](int frames, float, std::vector<float> &out) {
    out.clear();
    for (int f = 0; f < frames; ++f)
      for (int c = 0; c < 4; ++c) out.push_back(static_cast<float>(c + 1));
    return 4;
  };
  const NodeHandle stream = dsp.createNode(NodeKind::Stream, params);
  const NodeHandle dest = dsp.createNode(NodeKind::Destination, {});
  dsp.connect(dest, stream);
  std::vector<float> out;
  dsp.renderChannels(dest, 2, kRate, 4, out);
  CHECK(out == std::vector<float>{1, 2, 3, 4, 1, 2, 3, 4});
  // Quad down-mixes to stereo as L = (L + SL) / 2, R = (R + SR) / 2.
  dsp.renderStereo(dest, 1, kRate, out);
  CHECK(out == std::vector<float>{2, 3});
  dsp.clearInputs(dest);
  dsp.renderChannels(dest, 1, kRate, 4, out);
  CHECK(out == std::vector<float>(4, 0.0f));
}
