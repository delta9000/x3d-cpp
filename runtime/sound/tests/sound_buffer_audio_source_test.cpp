#include "AudioBackend.hpp"
#include "MediaTimeSystem.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "WavDecoder.hpp"
#include "X3DExecutionContext.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "immersive_fixtures.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::rms;
using namespace x3d::test::sound_detail;

namespace {

// An n-sample ascending ramp: the Buffer node plays it back sample-exactly at
// the output rate when the authored sampleRate matches.
MFFloat makeRamp(std::size_t n) {
  MFFloat ramp(n);
  for (std::size_t i = 0; i < n; ++i)
    ramp[i] = static_cast<float>(i + 1) / static_cast<float>(n);
  return ramp;
}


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

TEST_SUITE_BEGIN("sound_buffer_audio_source");

// a BufferAudioSource (§16.4.5) feeds its authored PCM `buffer` into the
// same Buffer node an AudioClip decodes into; playback follows the
// MediaTimeSystem lifecycle, loop repeats, gain scales.
TEST_CASE("buffer audio source scene") {
  const MFFloat ramp = makeRamp(8);

  // Non-loop: the ramp renders once — the lifecycle stops the node after one
  // pass (buffer seconds = 8 / 48000).
  {
    auto src = std::make_shared<BufferAudioSource>();
    src->setBuffer(ramp);
    src->setSampleRate(48000.0f);
    src->setStartTime(1.0);
    auto dest = std::make_shared<AudioDestination>();
    dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(src)});
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    X3DExecutionContext ctx;
    auto media = std::make_shared<MediaTimeSystem>();
    media->attach(src.get(), ctx);
    ctx.addSystem(media);
    sound.attach(dest.get(), ctx);
    std::vector<float> out;
    auto renderAt = [&](double t) {
      ctx.tick(t);
      sound.update(t, ctx);
      sound.render(x3d::test::kImmFrames, x3d::test::kImmSR, out);
    };
    renderAt(0.0);
    CHECK_MESSAGE((rms(out) < 1e-6), "buffer source: silent before startTime");
    renderAt(1.0);
    bool exact = true;
    for (int i = 0; i < x3d::test::kImmFrames && exact; ++i)
      exact = std::fabs(out[static_cast<std::size_t>(i)] - (i < 8 ? ramp[i] : 0.0f)) < 1e-6f;
    CHECK_MESSAGE((exact), "buffer source: one-shot PCM is silent beyond the final frame");
    sound.render(8, x3d::test::kImmSR, out);
    CHECK(out == std::vector<float>(8, 0.0f));
    renderAt(1.01);
    CHECK_MESSAGE((rms(out) < 1e-6 && !src->getIsActive()),
                  "buffer source: non-loop renders once, then the lifecycle stops it");
  }

  // Loop: the buffer repeats and the node stays active; gain scales the output.
  {
    auto src = std::make_shared<BufferAudioSource>();
    src->setBuffer(ramp);
    src->setSampleRate(48000.0f);
    src->setLoop(true);
    src->setStartTime(1.0);
    auto dest = std::make_shared<AudioDestination>();
    dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(src)});
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    X3DExecutionContext ctx;
    auto media = std::make_shared<MediaTimeSystem>();
    media->attach(src.get(), ctx);
    ctx.addSystem(media);
    sound.attach(dest.get(), ctx);
    std::vector<float> out;
    auto renderAt = [&](double t) {
      ctx.tick(t);
      sound.update(t, ctx);
      sound.render(x3d::test::kImmFrames, x3d::test::kImmSR, out);
    };
    renderAt(1.0);
    bool exact = true;
    for (int i = 0; i < x3d::test::kImmFrames && exact; ++i)
      exact = std::fabs(out[static_cast<std::size_t>(i)] - ramp[static_cast<std::size_t>(i) % 8]) < 1e-6f;
    CHECK_MESSAGE((exact), "buffer source: loop repeats the buffer");
    renderAt(2.0);
    CHECK_MESSAGE((src->getIsActive()), "buffer source: loop keeps the node active");
    src->setGain(0.5f);
    renderAt(2.1);
    exact = true;
    for (int i = 0; i < x3d::test::kImmFrames && exact; ++i) {
      const std::size_t k = static_cast<std::size_t>(i) % 8;
      exact = std::fabs(out[static_cast<std::size_t>(i)] - 0.5f * ramp[k]) < 1e-6f;
    }
    CHECK_MESSAGE((exact), "buffer source: gain scales the output");
  }
}

TEST_CASE("buffer audio source channels and duration") {
  {
    auto src = std::make_shared<BufferAudioSource>();
    src->setBuffer(MFFloat{0.5f, 1.0f, 0.25f, 0.5f});
    src->setNumberOfChannels(2);
    src->setSampleRate(48000.0f);
    src->setStartTime(1.0);
    auto dest = std::make_shared<AudioDestination>();
    dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(src)});
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    X3DExecutionContext ctx;
    auto media = std::make_shared<MediaTimeSystem>();
    media->attach(src.get(), ctx);
    ctx.addSystem(media);
    sound.attach(dest.get(), ctx);
    std::vector<float> out;
    ctx.tick(1.0);
    sound.update(1.0, ctx);
    sound.renderStereo(3, x3d::test::kImmSR, out);
    CHECK(out == std::vector<float>{0.5f, 0.25f, 1.0f, 0.5f, 0.0f, 0.0f});
    CHECK(src->getBufferLength() == 2);
    CHECK(src->getBufferDuration() == doctest::Approx(2.0 / 48000.0));
    CHECK(src->getChannelCount() == 2);
  }
  {
    auto src = std::make_shared<BufferAudioSource>();
    src->setBuffer(MFFloat{0.125f, 0.25f, 0.375f, 0.5f, -0.125f, -0.25f, -0.375f, -0.5f});
    src->setNumberOfChannels(2);
    src->setSampleRate(48000.0f);
    src->setBufferDuration(2.0 / 48000.0);
    src->setStartTime(1.0);
    auto dest = std::make_shared<AudioDestination>();
    dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(src)});
    SoundSystem sound(std::make_shared<BuiltinDspBackend>());
    X3DExecutionContext ctx;
    auto media = std::make_shared<MediaTimeSystem>();
    media->attach(src.get(), ctx);
    ctx.addSystem(media);
    sound.attach(dest.get(), ctx);
    std::vector<float> out;
    ctx.tick(1.0);
    sound.update(1.0, ctx);
    sound.renderStereo(3, x3d::test::kImmSR, out);
    CHECK(out == std::vector<float>{0.125f, -0.125f, 0.25f, -0.25f, 0.375f, -0.375f});
    CHECK(src->getBufferLength() == 4);
    CHECK(src->getBufferDuration() == doctest::Approx(4.0 / 48000.0));
  }
}

TEST_CASE("BufferAudioSource replaces authored PCM and updates its metadata") {
  auto src = std::make_shared<BufferAudioSource>();
  src->setBuffer(MFFloat{0.5f});
  src->setSampleRate(8000.0f);
  src->setLoop(true);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{src});
  X3DExecutionContext ctx;
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.attach(dest.get(), ctx);
  ctx.process();

  src->setBuffer(MFFloat{0.125f, 0.25f, -0.5f, -0.75f});
  src->setNumberOfChannels(2);
  src->setSampleRate(32000.0f);
  src->emitIsActive(true);
  sound.update(0.0, ctx);
  ctx.process();
  std::vector<float> out;
  sound.renderStereo(2, 32000.0f, out);
  CHECK(out == std::vector<float>{0.125f, -0.5f, 0.25f, -0.75f});
  CHECK(src->getBufferLength() == 2);
  CHECK(src->getBufferDuration() == doctest::Approx(2.0 / 32000.0));
  CHECK(src->getChannelCount() == 2);
}

TEST_CASE("BufferAudioSource URL playback preserves WAV channel identity") {
  auto wav = pcmHeader(8000, 2, 2, 2);
  wav.insert(wav.end(), {0x00, 0x40, 0x00, 0xE0, 0x00, 0x20, 0x00, 0xC0});
  auto src = std::make_shared<BufferAudioSource>();
  src->setUrl(MFString{"stereo.wav"});
  src->setStartTime(1.0);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{src});
  X3DExecutionContext ctx;
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(src.get(), ctx);
  ctx.addSystem(media);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.setAssetResolver([&](const std::string &, extract::AssetKind) {
    return extract::AssetResult::makeReady(wav);
  });
  sound.setAudioDecoder(io::wav::makeWavDecoder());
  sound.attach(dest.get(), ctx);
  ctx.tick(1.0);
  sound.update(1.0, ctx);
  std::vector<float> out;
  sound.renderStereo(2, 8000, out);
  CHECK(out == std::vector<float>{0.5f, -0.25f, 0.25f, -0.5f});
  CHECK(src->getSampleRate() == 8000.0f);
  CHECK(src->getBufferLength() == 2);
  CHECK(src->getChannelCount() == 2);
}

// the computed playback rate (playbackRate x detune in cents) is
// captured at activation, exactly like AudioClip.pitch. No authored sampleRate
// means the buffer's seconds are unknowable, so the node plays until stopTime
// (the AudioClip unknown-duration precedent) and stays active across the test.
TEST_CASE("buffer audio source rate capture") {
  auto src = std::make_shared<BufferAudioSource>();
  src->setBuffer(makeRamp(8));
  src->setLoop(true);
  src->setPlaybackRate(2.0f);
  src->setDetune(1200.0f);  // +1 octave over playbackRate 2 -> 4x
  src->setStartTime(1.0);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(src)});
  auto backend = std::make_shared<RecordingBackend>();
  SoundSystem sound(backend);
  X3DExecutionContext ctx;
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(src.get(), ctx);
  ctx.addSystem(media);
  sound.attach(dest.get(), ctx);
  ctx.tick(0.0);
  sound.update(0.0, ctx);
  ctx.tick(1.0);
  sound.update(1.0, ctx);
  src->setPlaybackRate(8.0f);
  src->setDetune(0.0f);
  ctx.tick(2.0);
  sound.update(2.0, ctx);
  CHECK_MESSAGE((src->getIsActive()), "buffer source: unknown duration keeps the node active");
  float rate = -1.0f;
  for (const auto &p : backend->setParams)
    if (p.param == Param::PlaybackRate) rate = p.value;
  CHECK_MESSAGE((rate == 4.0f), "buffer source: playbackRate x detune is captured at activation");
}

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

TEST_SUITE_END();
