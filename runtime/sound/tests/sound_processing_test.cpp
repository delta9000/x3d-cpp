// Sound source and processor timing, bypass, metering, and DSP edge cases.
#include "AudioBackend.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/BiquadFilter.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/Delay.hpp"
#include "x3d/nodes/DynamicsCompressor.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/WaveShaper.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_processing");

TEST_CASE("Oscillator and buffer sources render only during active unpaused time") {
  auto tone = oscillator(12000);
  auto samples = buffer({0, 1, 0, -1});
  const std::vector<std::shared_ptr<X3DSoundSourceNode>> sources{tone, samples};
  const MFFloat expected{0, 1, 0, -1};
  for (const auto &source : sources) {
    CAPTURE(source->nodeTypeName());
    source->setStartTime(1);
    source->setPauseTime(2);
    source->setStopTime(4);
    SoundScene rig({destination({source})});
    const auto audible = [&] {
      const auto pcm = rig.mono(4);
      REQUIRE(pcm.size() == expected.size());
      for (std::size_t i = 0; i < pcm.size(); ++i)
        CHECK(pcm[i] == doctest::Approx(expected[i]).epsilon(1e-5));
    };
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
    rig.ctx.tick(1);
    CHECK(source->getIsActive());
    audible();
    rig.ctx.tick(2);
    CHECK(source->getIsPaused());
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
    rig.ctx.postEvent(source.get(), "resumeTime", SFTime{3});
    rig.ctx.tick(3);
    CHECK_FALSE(source->getIsPaused());
    audible();
    rig.ctx.tick(4);
    CHECK_FALSE(source->getIsActive());
    CHECK(source->getElapsedTime() == 2);
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
  }
}

TEST_CASE("Timed sound processors gate their signal and bypass when disabled") {
  auto biquad = std::make_shared<BiquadFilter>();
  biquad->setType(BiquadTypeFilterChoices::LOWSHELF);
  biquad->setFrequency(4000);
  biquad->setGain(-6);
  biquad->setChildren({buffer({0.5f})});
  auto delay = std::make_shared<Delay>();
  delay->setGain(0.5f);
  delay->setChildren({buffer({0.5f})});
  auto compressor = std::make_shared<DynamicsCompressor>();
  compressor->setGain(0.5f);
  compressor->setChildren({buffer({0.5f})});
  auto gain = std::make_shared<Gain>();
  gain->setGain(0.5f);
  gain->setChildren({buffer({0.5f})});
  auto shaper = std::make_shared<WaveShaper>();
  shaper->setGain(0.5f);
  shaper->setCurve({-1, 1});
  shaper->setChildren({buffer({0.5f})});
  auto convolver = std::make_shared<Convolver>();
  convolver->setBuffer({0.5f});
  convolver->setChildren({buffer({0.5f})});

  const std::vector<std::shared_ptr<X3DSoundProcessingNode>> processors{
      biquad, delay, compressor, gain, shaper, convolver};
  for (const auto &processor : processors) {
    CAPTURE(processor->nodeTypeName());
    processor->setStartTime(1);
    processor->setPauseTime(2);
    processor->setStopTime(4);
    SoundScene rig({destination({processor})});
    CHECK(rig.mono(1) == MFFloat{0});
    rig.ctx.tick(1);
    CHECK(processor->getIsActive());
    const auto first = rig.mono(512).back();
    CHECK(first > 0.0f);
    CHECK(first < 0.49f);
    rig.ctx.tick(2);
    CHECK(processor->getIsPaused());
    CHECK(rig.mono(1) == MFFloat{0});
    rig.ctx.postEvent(processor.get(), "resumeTime", SFTime{3});
    rig.ctx.tick(3);
    CHECK_FALSE(processor->getIsPaused());
    CHECK(rig.mono(512).back() == doctest::Approx(first));
    rig.ctx.tick(4);
    CHECK_FALSE(processor->getIsActive());
    CHECK(processor->getElapsedTime() == 2);
    CHECK(rig.mono(1) == MFFloat{0});
    rig.ctx.postEvent(processor.get(), "enabled", SFBool{false});
    rig.ctx.tick(5);
    CHECK(rig.mono(4) == MFFloat(4, 0.5f));
  }
}

TEST_CASE("Gain applies linear amplification at activation without a tail") {
  auto gain = std::make_shared<Gain>();
  gain->setChildren({buffer({0.5f})});
  gain->setStartTime(1);
  gain->setStopTime(2);
  gain->setGain(2.0f);
  SoundScene rig({destination({gain})});
  CHECK(rig.ctx.postEvent(gain.get(), "tailTime", SFTime{1.0}) == FieldWriteResult::Filtered);
  CHECK(rig.mono(1) == MFFloat{0.0f});
  rig.ctx.tick(1.0);
  CHECK(rig.mono(1) == MFFloat{1.0f});
  rig.ctx.postEvent(gain.get(), "gain", SFFloat{-0.5f});
  rig.ctx.tick(1.5);
  CHECK(rig.mono(1) == MFFloat{-0.25f});
  rig.ctx.tick(2.0);
  CHECK(rig.mono(1) == MFFloat{0.0f});
  CHECK(gain->getTailTime() == 0);
}

TEST_CASE("Typed sound processor setters enforce the concrete zero tail") {
  Gain gain;
  Analyser analyser;
  X3DSoundProcessingNode &gainBase = gain;
  X3DSoundProcessingNode &analyserBase = analyser;
  const SFTime nonzero = 0.5;
  CHECK_THROWS_AS(gain.setTailTime(nonzero), std::out_of_range);
  CHECK_THROWS_AS(gainBase.setTailTime(SFTime{0.25}), std::out_of_range);
  CHECK_THROWS_AS(analyser.setTailTime(nonzero), std::out_of_range);
  CHECK_THROWS_AS(analyserBase.setTailTime(SFTime{0.25}), std::out_of_range);
  CHECK_NOTHROW(gainBase.setTailTime(SFTime{0}));
  CHECK_NOTHROW(analyserBase.setTailTime(SFTime{0}));
  CHECK(gain.getTailTime() == 0);
  CHECK(analyser.getTailTime() == 0);

  Convolver convolver;
  X3DSoundProcessingNode &convolverBase = convolver;
  CHECK_NOTHROW(convolverBase.setTailTime(nonzero));
  CHECK(convolverBase.getTailTime() == nonzero);
  CHECK_THROWS_AS(convolverBase.setTailTime(SFTime{-1}), std::out_of_range);
}

TEST_CASE("DynamicsCompressor publishes the applied reduction after a stereo render") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({nullptr, buffer({1})});
  auto compressor = std::make_shared<DynamicsCompressor>();
  compressor->setChildren({merger});
  compressor->setThreshold(-12);
  compressor->setRatio(2);
  compressor->setKnee(0);
  compressor->setAttack(0);
  SoundScene rig({destination({compressor})});
  auto out = rig.stereo(1);
  REQUIRE(out.size() == 2);
  CHECK(out[0] == 0);
  CHECK(out[1] == doctest::Approx(std::pow(10.0, -6.0 / 20.0)));
  rig.ctx.tick(1);
  CHECK(compressor->getReduction() == doctest::Approx(6));
  auto right = std::dynamic_pointer_cast<BufferAudioSource>(merger->getChildren()[1]);
  rig.ctx.postEvent(right.get(), "gain", SFFloat{0.0f});
  rig.ctx.tick(1.25);
  CHECK(rig.stereo(1) == MFFloat{0, 0});
  rig.ctx.tick(1.5);
  CHECK(compressor->getReduction() == 0);
  rig.ctx.postEvent(right.get(), "gain", SFFloat{1.0f});
  rig.ctx.postEvent(compressor.get(), "enabled", false);
  rig.ctx.tick(2);
  CHECK(rig.stereo(1) == MFFloat{0, 1});
  rig.ctx.tick(3);
  CHECK(compressor->getReduction() == 0);
}

TEST_CASE("Fractional delay wraps at the start of the ring on both channels") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1, 0, 0}), buffer({0, 1, 0})});
  auto delay = std::make_shared<Delay>();
  delay->setChildren({merger});
  delay->setMaxDelayTime(1);
  delay->setDelayTime(1e-25);
  SoundScene rig({destination({delay})});
  CHECK(rig.stereo(1) == MFFloat{1, 0});
  rig.ctx.postEvent(delay.get(), "delayTime", SFTime{0.5 / kRate});
  rig.ctx.tick(1);
  const auto out = rig.stereo(1);
  REQUIRE(out.size() == 2);
  CHECK(out[0] == doctest::Approx(0.5));
  CHECK(out[1] == doctest::Approx(0.5));
}

TEST_CASE("A non-finite sample or parameter does not poison a BiquadFilter") {
  BuiltinDspBackend dsp;
  NodeParams bp;
  bp.samples = {std::numeric_limits<float>::quiet_NaN(), 1, 1, 1, 1, 1, 1, 1};
  bp.sampleRate = kRate;
  const auto src = dsp.createNode(NodeKind::Buffer, bp);
  dsp.setParam(src, Param::PlaybackState, 1);
  NodeParams fp;
  fp.frequency = 1000;
  const auto filter = dsp.createNode(NodeKind::Biquad, fp);
  dsp.connect(filter, src);
  MFFloat out;
  dsp.render(filter, 8, kRate, out);
  REQUIRE(out.size() == 8);
  CHECK(out[0] == 0.0f);
  for (float s : out) CHECK(std::isfinite(s));
  // The filter runs again on the following samples (the last one blends the
  // looped NaN back in, so stop before it).
  CHECK(out[1] > 0.0f);
  CHECK(out[6] > out[1]);

  // A NaN cutoff passes the input through.
  dsp.setParam(filter, Param::Frequency, std::numeric_limits<float>::quiet_NaN());
  dsp.render(filter, 8, kRate, out);
  for (float s : out) CHECK((s == 1.0f || s == 0.0f));
}

TEST_SUITE_END();
