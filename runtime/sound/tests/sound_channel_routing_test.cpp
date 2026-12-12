#include "AudioBackend.hpp"
#include "SoundSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/ChannelSelector.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::goertzel;
using x3d::test::rms;
using x3d::test::rmsL;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_channel_routing");

TEST_CASE(
    "ChannelMerger assigns input slots and preserves stereo through Gain") {
  auto merger = std::make_shared<ChannelMerger>();
  auto left = oscillator(400.0f);
  auto right = oscillator(800.0f);
  SUBCASE("two tones go to separate ears") {
    merger->setChildren({left, right});
    auto gain = std::make_shared<Gain>();
    gain->setChildren({merger});
    gain->setGain(0.5f);
    SoundScene rig({destination({gain})});
    const auto out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 0), 400.0, kRate) == doctest::Approx(0.5));
    CHECK(goertzel(ear(out, 0), 800.0, kRate) < 1e-5);
    CHECK(goertzel(ear(out, 1), 400.0, kRate) < 1e-5);
    CHECK(goertzel(ear(out, 1), 800.0, kRate) == doctest::Approx(0.5));
    rig.ctx.tick(1.0);
    CHECK(merger->getChannelCount() == 2);
  }
  SUBCASE("an empty left input leaves the right input in its slot") {
    merger->setChildren({nullptr, right});
    SoundScene rig({destination({merger})});
    const auto out = rig.stereo(4800);
    CHECK(rmsL(out) == 0.0);
    CHECK(goertzel(ear(out, 1), 800.0, kRate) == doctest::Approx(1.0));
  }
}

TEST_CASE("ChannelMerger downmixes each multichannel input in its own slot") {
  auto stereo = buffer({0.25f, 0.75f});
  stereo->setNumberOfChannels(2);
  auto quad = buffer({0.125f, 0.25f, 0.375f, 0.5f});
  quad->setNumberOfChannels(4);
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({stereo, quad});
  SoundScene rig({destination({merger})});
  CHECK(rig.stereo(1) == MFFloat{0.5f, 0.3125f});
  rig.ctx.tick(0.25);
  CHECK(merger->getChannelCount() == 2);
  rig.ctx.postEvent(merger.get(), "channelInterpretation", ChannelInterpretationChoices::DISCRETE);
  rig.ctx.tick(0.5);
  CHECK(rig.stereo(1) == MFFloat{0.25f, 0.125f});
}

TEST_CASE("ChannelSplitter outputs feed the corresponding receiving nodes") {
  auto stereo = std::make_shared<ChannelMerger>();
  stereo->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({stereo});
  auto left = std::make_shared<Gain>();
  auto right = std::make_shared<Gain>();
  splitter->setOutputs({left, right});

  auto swapped = std::make_shared<ChannelMerger>();
  swapped->setChildren({right, left});
  SoundScene rig({destination({swapped}), splitter});
  const auto out = rig.stereo(4800);
  CHECK(goertzel(ear(out, 0), 800.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 0), 400.0, kRate) < 1e-5);
  CHECK(goertzel(ear(out, 1), 400.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 1), 800.0, kRate) < 1e-5);
}

TEST_CASE("ChannelSplitter preserves sparse output indices across width changes") {
  MFFloat samples(kMaxAudioChannels, 0.0f);
  samples.front() = 0.125f;
  samples.back() = 0.75f;
  auto source = buffer(std::move(samples));
  source->setNumberOfChannels(kMaxAudioChannels);
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({source});
  auto first = std::make_shared<Gain>();
  auto last = std::make_shared<Gain>();
  auto overflow = std::make_shared<Gain>();
  MFNode outputs(kMaxAudioChannels + 1);
  outputs.front() = first;
  outputs[kMaxAudioChannels - 1] = last;
  outputs.back() = overflow;
  splitter->setOutputs(outputs);
  SoundScene rig({splitter, destination({first}), destination({last}), destination({overflow})});
  CHECK(rig.mono(1, 0) == MFFloat{0.125f});
  CHECK(rig.mono(1, 1) == MFFloat{0.75f});
  CHECK(rig.mono(1, 2) == MFFloat{0.0f});
  rig.ctx.tick(0.25);
  CHECK(splitter->getChannelCount() == kMaxAudioChannels);

  source->setBuffer(MFFloat{0.25f, 0.75f});
  source->setNumberOfChannels(2);
  outputs.front().reset();
  outputs[1] = first;
  splitter->setOutputs(outputs);
  rig.ctx.tick(0.5);
  CHECK(rig.mono(1, 0) == MFFloat{0.75f});
  CHECK(rig.mono(1, 1) == MFFloat{0.0f});
  rig.ctx.tick(0.75);
  CHECK(splitter->getChannelCount() == 2);

  splitter->setEnabled(false);
  splitter->setGain(0.25f);
  rig.ctx.tick(1.0);
  CHECK(rig.mono(1, 0) == MFFloat{0.5f});
  CHECK(rig.mono(1, 1) == MFFloat{0.5f});
  CHECK(rig.mono(1, 2) == MFFloat{0.5f});
}

TEST_CASE("Channel meters publish in graph enrollment order") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({0.5f}), buffer({0.25f})});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({merger});

  std::vector<std::string> events;
  SoundScene rig({destination({selector})});
  rig.ctx.addNodeFieldWriteListener(selector.get(), [&](const FieldAddress &field) {
    if (field.field == "channelCount") events.emplace_back("Selector");
  });
  rig.ctx.addNodeFieldWriteListener(merger.get(), [&](const FieldAddress &field) {
    if (field.field == "channelCount") events.emplace_back("Merger");
  });
  rig.stereo(16);
  rig.ctx.tick(0.125);
  CHECK(events == std::vector<std::string>{"Selector", "Merger"});
}

TEST_CASE("ChannelSelector uses the configured width and Web Audio mix rules") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({merger});
  selector->setChannelSelection(1);

  SUBCASE("MAX selects the second channel and reports both input channels") {
    SoundScene rig({destination({selector})});
    auto out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 0), 800.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(ear(out, 1), 400.0, kRate) < 1e-5);
    rig.ctx.postEvent(selector.get(), "channelSelection", SFInt32{0});
    rig.ctx.tick(1.0);
    out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 1), 400.0, kRate) == doctest::Approx(1.0));
    CHECK(selector->getChannelCount() == 2);
  }
  SUBCASE("EXPLICIT expands mono with SPEAKERS and zero-fills with DISCRETE") {
    selector->setChildren({oscillator(800.0f)});
    selector->setChannelCountMode(ChannelCountModeChoices::EXPLICIT);
    // A previous runtime observation must never configure the next attachment.
    selector->emitChannelCount(1);
    SoundScene rig({destination({selector})});
    CHECK(goertzel(rig.mono(4800), 800.0, kRate) == doctest::Approx(1.0));
    rig.ctx.postEvent(selector.get(), "channelInterpretation",
                      ChannelInterpretationChoices::DISCRETE);
    rig.ctx.tick(1.0);
    CHECK(rms(rig.mono(4800)) == 0.0);
  }
  SUBCASE("a selection outside the stereo width is silent") {
    selector->setChannelSelection(2);
    SoundScene rig({destination({selector})});
    CHECK(rms(rig.mono(4800)) == 0.0);
  }
}

TEST_CASE("ChannelSelector accepts the last supported index and bypasses when disabled") {
  MFFloat samples(kMaxAudioChannels, 0.0f);
  samples.front() = 0.125f;
  samples[1] = 0.25f;
  samples.back() = 0.75f;
  auto source = buffer(std::move(samples));
  source->setNumberOfChannels(kMaxAudioChannels);
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({source});
  selector->setGain(0.5f);
  selector->setChannelSelection(kMaxAudioChannels - 1);
  SoundScene rig({destination({selector})});
  CHECK(rig.stereo(1) == MFFloat{0.375f, 0.375f});
  rig.ctx.tick(0.25);
  CHECK(selector->getChannelCount() == kMaxAudioChannels);
  rig.ctx.postEvent(selector.get(), "channelSelection", SFInt32{2147483647});
  rig.ctx.tick(0.5);
  CHECK(rig.stereo(1) == MFFloat{0.0f, 0.0f});
  rig.ctx.postEvent(selector.get(), "enabled", false);
  rig.ctx.tick(0.75);
  CHECK(rig.stereo(1) == MFFloat{0.125f, 0.25f});
}

TEST_CASE("Channel mixing follows every speaker layout and count mode") {
  constexpr float h = 0.7071067811865476f;
  const MFFloat mono{0.125f};
  const MFFloat stereo{0.125f, 0.25f};
  const MFFloat quad{0.125f, 0.25f, 0.375f, 0.5f};
  const MFFloat surround{0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f};
  struct Conversion {
    MFFloat input;
    MFFloat expected;
  };
  // Web Audio 1.0 sections 4.4 and 4.5. Values identify each input channel,
  // including the LFE channel, which must disappear on down-mix.
  const std::vector<Conversion> conversions{
      {mono, {mono[0], mono[0]}},
      {mono, {mono[0], mono[0], 0, 0}},
      {mono, {0, 0, mono[0], 0, 0, 0}},
      {stereo, {stereo[0], stereo[1], 0, 0}},
      {stereo, {stereo[0], stereo[1], 0, 0, 0, 0}},
      {quad, {quad[0], quad[1], 0, 0, quad[2], quad[3]}},
      {stereo, {0.5f * (stereo[0] + stereo[1])}},
      {quad, {0.25f * (quad[0] + quad[1] + quad[2] + quad[3])}},
      {surround, {h * (surround[0] + surround[1]) + surround[2] +
                  0.5f * (surround[4] + surround[5])}},
      {quad, {0.5f * (quad[0] + quad[2]), 0.5f * (quad[1] + quad[3])}},
      {surround, {surround[0] + h * (surround[2] + surround[4]),
                  surround[1] + h * (surround[2] + surround[5])}},
      {surround, {surround[0] + h * surround[2], surround[1] + h * surround[2],
                  surround[4], surround[5]}},
      {quad, {quad[0], quad[1], quad[2]}},
      {{quad[0], quad[1], quad[2]}, {quad[0], quad[1], quad[2], 0}},
  };

  for (const auto &[input, expected] : conversions) {
    const int inputWidth = static_cast<int>(input.size());
    const int targetWidth = static_cast<int>(expected.size());
    CAPTURE(inputWidth);
    CAPTURE(targetWidth);
    BuiltinDspBackend dsp;
    NodeParams source;
    source.samples = input;
    source.sampleChannels = inputWidth;
    source.sampleRate = kRate;
    const auto sourceHandle = dsp.createNode(NodeKind::Buffer, source);
    dsp.setParam(sourceHandle, Param::PlaybackState, 1);
    NodeParams mixer;
    mixer.channelCount = targetWidth;
    const auto mix = dsp.createNode(NodeKind::Gain, mixer);
    dsp.connect(mix, sourceHandle);
    const auto probe = dsp.createNode(NodeKind::ChannelSelector, {});
    dsp.connect(probe, mix);

    auto verify = [&](ChannelCountMode mode, ChannelInterpretation interpretation,
                      const MFFloat &samples) {
      CAPTURE(static_cast<int>(mode));
      CAPTURE(static_cast<int>(interpretation));
      dsp.setParam(mix, Param::ChannelCountMode, static_cast<float>(mode));
      dsp.setParam(mix, Param::ChannelInterpretation, static_cast<float>(interpretation));
      // Read each lane through a selector so the final render's own conversion
      // cannot stand in for mixing at the Gain node.
      for (std::size_t i = 0; i <= samples.size(); ++i) {
        CAPTURE(i);
        dsp.setParam(probe, Param::ChannelSelection, static_cast<float>(i));
        MFFloat out;
        dsp.render(probe, 1, kRate, out);
        REQUIRE(out.size() == 1);
        CHECK(out[0] == doctest::Approx(i < samples.size() ? samples[i] : 0.0f));
      }
    };

    verify(ChannelCountMode::Max, ChannelInterpretation::Speakers, input);
    verify(ChannelCountMode::ClampedMax, ChannelInterpretation::Speakers,
           targetWidth < inputWidth ? expected : input);
    verify(ChannelCountMode::Explicit, ChannelInterpretation::Speakers, expected);
    verify(ChannelCountMode::Max, ChannelInterpretation::Discrete, input);
    MFFloat discrete = input;
    discrete.resize(std::min(input.size(), expected.size()));
    verify(ChannelCountMode::ClampedMax, ChannelInterpretation::Discrete, discrete);
    discrete.resize(expected.size());
    verify(ChannelCountMode::Explicit, ChannelInterpretation::Discrete, discrete);
  }
}

TEST_CASE("The backend's configured count controls clamped stereo downmix") {
  BuiltinDspBackend dsp;
  NodeParams constant;
  constant.samples = {1};
  constant.sampleRate = kRate;
  const auto right = dsp.createNode(NodeKind::Buffer, constant);
  dsp.setParam(right, Param::PlaybackState, 1);
  const auto merger = dsp.createNode(NodeKind::ChannelMerger, {});
  dsp.connect(merger, dsp.createNode(NodeKind::Gain, {}));
  dsp.connect(merger, right);
  NodeParams p;
  p.channelCount = 1;
  p.channelCountMode = ChannelCountMode::ClampedMax;
  const auto selector = dsp.createNode(NodeKind::ChannelSelector, p);
  dsp.connect(selector, merger);
  MFFloat out;
  dsp.render(selector, 1, kRate, out);
  CHECK(out == MFFloat{0.5f});
  dsp.setParam(selector, Param::ChannelInterpretation, static_cast<float>(ChannelInterpretation::Discrete));
  dsp.render(selector, 1, kRate, out);
  CHECK(out == MFFloat{0});
  dsp.setParam(selector, Param::ChannelCount, 2);
  dsp.setParam(selector, Param::ChannelSelection, 1);
  dsp.render(selector, 1, kRate, out);
  CHECK(out == MFFloat{1});

  dsp.setParam(merger, Param::ChannelCount, 1);
  dsp.setParam(merger, Param::ChannelCountMode, static_cast<float>(ChannelCountMode::ClampedMax));
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0.5f});
  dsp.setParam(merger, Param::ChannelInterpretation, static_cast<float>(ChannelInterpretation::Discrete));
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0});
}

TEST_CASE("A shared pending media source feeds both merger slots after one decode") {
  auto clip = std::make_shared<AudioClip>();
  auto movie = std::make_shared<MovieTexture>();
  SFNode source;
  SUBCASE("audio clip") { clip->setUrl({"clip"}); source = clip; }
  SUBCASE("movie audio") { movie->setUrl({"movie"}); source = movie; }
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({source, source});
  auto dest = destination({merger});
  bool ready = false;
  int decodes = 0;
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  sound.setAssetResolver([&](const auto &, auto) {
    return ready ? extract::AssetResult::makeReady({1}) : extract::AssetResult::makePending();
  });
  const auto decode = [&](const auto &) {
    ++decodes;
    DecodedAudio audio;
    audio.ok = true;
    audio.sampleRate = kRate;
    audio.samples = {1, -0.5f};
    return audio;
  };
  sound.setAudioDecoder(decode);
  sound.setMovieAudioDecoder(decode);
  sound.attach(dest.get(), ctx);
  clip->emitIsActive(true);
  movie->emitIsActive(true);
  ready = true;
  sound.update(0, ctx);
  CHECK(decodes == 1);
  MFFloat out;
  sound.renderStereo(2, kRate, out);
  CHECK(out == MFFloat{1, 1, -0.5f, -0.5f});
}

TEST_CASE("Splitting and merging apply each gain once and detach removes live taps") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1}), buffer({-1})});
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({merger});
  auto receiver = std::make_shared<ChannelSelector>();
  splitter->setOutputs({nullptr, receiver});
  SoundScene rig({splitter, destination({receiver})});
  rig.ctx.postEvent(merger.get(), "gain", 0.5f);
  rig.ctx.postEvent(splitter.get(), "gain", 0.25f);
  rig.ctx.postEvent(receiver.get(), "gain", 0.5f);
  rig.ctx.tick(1);
  CHECK(rig.mono(1) == MFFloat{-0.0625f});
  rig.sound->detach(splitter.get(), rig.ctx);
  CHECK(rig.mono(1) == MFFloat{0});
  rig.sound->attach(splitter.get(), rig.ctx);
  rig.sound->attach(splitter.get(), rig.ctx);
  CHECK(rig.mono(1) == MFFloat{-0.0625f});
}

TEST_CASE("A disabled merger passes its input without gain; an inactive one is silent") {
  BuiltinDspBackend dsp;
  NodeParams constant;
  constant.samples = {1};
  constant.sampleRate = kRate;
  const auto left = dsp.createNode(NodeKind::Buffer, constant);
  dsp.setParam(left, Param::PlaybackState, 1);
  NodeParams mp;
  mp.gain = 0.25f;
  const auto merger = dsp.createNode(NodeKind::ChannelMerger, mp);
  dsp.connect(merger, left);
  MFFloat out;
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0.25f});
  dsp.setParam(merger, Param::Enabled, 0);
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{1});
  dsp.setParam(merger, Param::Enabled, 1);
  dsp.setParam(merger, Param::PlaybackState, 0);
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0});
}

TEST_SUITE_END();
