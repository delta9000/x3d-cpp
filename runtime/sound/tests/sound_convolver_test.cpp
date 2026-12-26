#include "doctest/doctest.h"
#include "dsp_metrics.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/Gain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::rms;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_convolver");

TEST_CASE("Convolver applies a mono impulse response across render blocks") {
  MFFloat samples(32, 0.0f);
  samples[0] = 1.0f;
  auto impulse = buffer(samples);
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({impulse});

  SUBCASE("a unit delta is identity") {
    convolver->setBuffer({1.0f});
    SoundScene rig({destination({convolver})});
    CHECK(rig.mono(32) == samples);
  }
  SUBCASE("a delayed delta retains input between blocks") {
    convolver->setBuffer({0.0f, 0.0f, 0.0f, 1.0f});
    SoundScene rig({destination({convolver})});
    CHECK(rms(rig.mono(2)) == 0.0);
    auto output = rig.mono(30);
    REQUIRE(output.size() == 30);
    CHECK(output[1] == 1.0f);
    CHECK(rms(output) == doctest::Approx(1.0 / std::sqrt(30.0)));

    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{0.5f});
    rig.ctx.tick(1.0);
    CHECK(rig.mono(32)[0] == 0.5f);

    rig.ctx.postEvent(convolver.get(), "normalize", SFBool{true});
    rig.ctx.tick(2.0);
    CHECK(rig.mono(32)[0] == 0.5f);

    // A same-value write installs the IR again under the current flag.
    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{0.5f});
    rig.ctx.tick(2.25);
    const auto normalized = doctest::Approx(0.00125 * 44100.0 / kRate).epsilon(1e-6);
    CHECK(rig.mono(32)[0] == normalized);

    // The two writes belong to one tick. The buffer captures the flag
    // at the time of the buffer write.
    REQUIRE(rig.ctx.writeField(convolver.get(), "buffer", MFFloat{1.0f}) == FieldWriteResult::Ok);
    REQUIRE(rig.ctx.writeField(convolver.get(), "normalize", SFBool{false}) == FieldWriteResult::Ok);
    rig.ctx.tick(2.5);
    CHECK(rig.mono(32)[0] == normalized);

    convolver->setBuffer(MFFloat{1.0f});
    rig.ctx.tick(2.75);
    CHECK(rig.mono(32)[0] == 1.0f);

    rig.ctx.postEvent(convolver.get(), "enabled", SFBool{false});
    rig.ctx.tick(3.0);
    CHECK(rig.mono(32) == samples);
  }
}

TEST_CASE("Convolver fields load the same in either order") {
  // Writers put buffer before normalize.
  auto convolver = std::make_shared<Convolver>();
  convolver->setBuffer({0.5f});
  convolver->setNormalize(true);
  CHECK(convolver->bufferNormalization());
  convolver->setNormalize(false);
  CHECK_FALSE(convolver->bufferNormalization());

  // Once it plays, a change waits for the next buffer write.
  SoundScene rig({destination({convolver})});
  convolver->setNormalize(true);
  CHECK_FALSE(convolver->bufferNormalization());
  convolver->setBuffer({0.5f});
  CHECK(convolver->bufferNormalization());
}

TEST_CASE("Convolver normalization calibrates to power and render rate on every channel") {
  for (const float sampleRate : {44100.0f, 48000.0f}) {
    CAPTURE(sampleRate);
    auto src = buffer({1.0f, 0.0f, 0.0f, 0.5f});
    src->setNumberOfChannels(2);
    src->setSampleRate(sampleRate);
    auto convolver = std::make_shared<Convolver>();
    convolver->setBuffer({0.25f, 0.5f});
    convolver->setNormalize(true);
    convolver->setGain(0.5f);
    convolver->setChildren({src});
    SoundScene rig({destination({convolver})});
    std::vector<float> out;
    rig.sound->renderStereo(2, sampleRate, out);
    REQUIRE(out.size() == 4);
    const double rmsPower = std::sqrt((0.25 * 0.25 + 0.5 * 0.5) / 2.0);
    const double scale = 0.5 * 0.00125 * 44100.0 / (sampleRate * rmsPower);
    CHECK(out[0] == doctest::Approx(0.25 * scale).epsilon(1e-7));
    CHECK(out[1] == 0.0f);
    CHECK(out[2] == doctest::Approx(0.5 * scale).epsilon(1e-7));
    CHECK(out[3] == doctest::Approx(0.125 * scale).epsilon(1e-7));
  }
}

TEST_CASE("Split mono convolvers and a merger render a stereo response matrix") {
  auto source = buffer({1, 0, 0, 0, 0, 0, 0, 0,
                        0, 1, 0, 0, 0, 0, 0, 0});
  source->setNumberOfChannels(2);
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({source});
  auto inputLeft = std::make_shared<Gain>();
  auto inputRight = std::make_shared<Gain>();
  splitter->setOutputs({inputLeft, inputRight});

  const auto filter = [](const SFNode &input, MFFloat response) {
    auto convolver = std::make_shared<Convolver>();
    convolver->setBuffer(std::move(response));
    convolver->setChildren({input});
    return convolver;
  };
  auto outputLeft = std::make_shared<Gain>();
  outputLeft->setChildren({filter(inputLeft, {0.5f}), filter(inputRight, {0, 0.25f})});
  auto outputRight = std::make_shared<Gain>();
  outputRight->setChildren({filter(inputLeft, {0, 0, -0.125f}), filter(inputRight, {0, 0, 0.75f})});
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({outputLeft, outputRight});
  SoundScene rig({destination({merger}), splitter});

  CHECK(rig.stereo(2) == MFFloat{0.5f, 0, 0, 0});
  CHECK(rig.stereo(3) == MFFloat{0.25f, -0.125f, 0, 0.75f, 0, 0});
  rig.ctx.tick(1);
  CHECK(merger->getChannelCount() == 2);
}

TEST_CASE("Convolver respects start, pause, resume and stop times") {
  auto convolver = std::make_shared<Convolver>();
  convolver->setBuffer({1});
  convolver->setChildren({buffer({1})});
  convolver->setGain(0.25f);
  convolver->setStartTime(1);
  convolver->setPauseTime(2);
  convolver->setStopTime(4);
  SoundScene rig({destination({convolver})});
  CHECK(rig.mono(1) == MFFloat{0});
  rig.ctx.tick(1);
  CHECK(convolver->getIsActive());
  CHECK(rig.mono(1) == MFFloat{0.25f});
  rig.ctx.tick(2);
  CHECK(convolver->getIsPaused());
  CHECK(rig.mono(1) == MFFloat{0});
  rig.ctx.postEvent(convolver.get(), "resumeTime", SFTime{3});
  rig.ctx.tick(3);
  CHECK_FALSE(convolver->getIsPaused());
  CHECK(rig.mono(1) == MFFloat{0.25f});
  rig.ctx.tick(4);
  CHECK_FALSE(convolver->getIsActive());
  CHECK(convolver->getElapsedTime() == 2);
  CHECK(rig.mono(1) == MFFloat{0});
}

TEST_CASE("Convolver isolates stereo histories and clears the tail on IR replacement or stop") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1, 0, 0}), buffer({0, 1, 0})});
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({merger});
  convolver->setBuffer({0, 1});
  SoundScene rig({destination({convolver})});
  CHECK(rig.stereo(1) == MFFloat{0, 0});
  SUBCASE("unchanged IR keeps the tail across ticks") {
    rig.ctx.tick(1);
    CHECK(rig.stereo(2) == MFFloat{1, 0, 0, 1});
  }
  SUBCASE("same-length replacement drops pending taps") {
    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{0, 0.5f});
    rig.ctx.tick(1);
    CHECK(rig.stereo(2) == MFFloat{0, 0, 0, 0.5f});
    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{});
    rig.ctx.tick(2);
    CHECK(rig.stereo(3) == MFFloat(6, 0));
  }
  SUBCASE("a new activation starts with empty history") {
    rig.ctx.postEvent(convolver.get(), "stopTime", SFTime{1});
    rig.ctx.tick(1);
    rig.ctx.postEvent(convolver.get(), "startTime", SFTime{2});
    rig.ctx.tick(2);
    CHECK(convolver->getIsActive());
    CHECK(rig.stereo(1) == MFFloat{0, 0});
  }
}

TEST_CASE("A nonfinite impulse tap is silent and an unchanged IR retains its tail") {
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({buffer({1, 0})});
  convolver->setBuffer({std::numeric_limits<float>::quiet_NaN(), 1});
  SoundScene rig({destination({convolver})});
  CHECK(rig.mono(1) == MFFloat{0});
  rig.ctx.tick(1);
  CHECK(rig.mono(1) == MFFloat{1});
}

TEST_CASE("Convolver with a long impulse response matches direct convolution across odd blocks") {
  // 9,000 taps run through the partitioned FFT path (B = 256), with render
  // blocks that start and end inside partitions.
  std::uint32_t seed = 12345;
  const auto noise = [&seed] {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
  };
  MFFloat input(997), ir(9000);
  for (auto &v : input) v = noise();
  for (std::size_t i = 0; i < ir.size(); ++i)
    ir[i] = 0.02f * noise() * static_cast<float>(std::exp(-double(i) / 3000.0));
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({buffer(input)});
  convolver->setBuffer(ir);
  SoundScene rig({destination({convolver})});

  std::vector<float> output;
  for (int frames : {1, 127, 1000, 4097, 256, 3, 9000, 5519}) {
    const auto block = rig.mono(frames);
    output.insert(output.end(), block.begin(), block.end());
  }
  double worst = 0.0;
  for (std::size_t n = 0; n < output.size(); ++n) {
    double expected = 0.0;
    for (std::size_t k = 0; k <= n && k < ir.size(); ++k)
      expected += double(ir[k]) * input[(n - k) % input.size()];
    worst = std::max(worst, std::abs(expected - output[n]));
  }
  CHECK(worst < 1e-4);
}

TEST_SUITE_END();
