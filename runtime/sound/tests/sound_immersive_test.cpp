// sound_immersive_test.cpp — Immersive Sound (§16.4.2 AudioClip, §16.4.5
// BufferAudioSource, §16.4.17 Sound) on the built-in backend: the ellipsoid and
// Buffer fixtures shared with the swap-test, the WAV decoder, a Sound{AudioClip}
// scene through SoundSystem (url -> resolver -> decoder -> Buffer;
// isActive/isPaused/pitch -> playback), and BufferAudioSource scenes (authored
// PCM -> the same Buffer node; MediaTimeSystem lifecycle, loop, gain, channels).

#include "doctest/doctest.h"
#include "Attenuation.hpp"
#include "AudioBackend.hpp"
#include "SoundSystem.hpp"
#include "RecordingBackend.hpp"
#include "MediaTimeSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "WavDecoder.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "tests/dsp_metrics.hpp"
#include "tests/immersive_fixtures.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::goertzel;
using x3d::test::rms;
using x3d::test::rmsStereo;

static std::vector<std::uint8_t> pcmHeader(int rate, int channels, int bytesPerSample, int frames) {
  std::vector<std::uint8_t> b;
  auto u32 = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(std::uint8_t(v >> (8 * i))); };
  auto u16 = [&](std::uint16_t v) { b.push_back(std::uint8_t(v)); b.push_back(std::uint8_t(v >> 8)); };
  const int frameBytes = channels * bytesPerSample;
  const auto data = std::uint32_t(frames * frameBytes);
  b.insert(b.end(), {'R', 'I', 'F', 'F'}); u32(36 + data + (data & 1u));
  b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}); u32(16);
  u16(1); u16(std::uint16_t(channels)); u32(std::uint32_t(rate));
  u32(std::uint32_t(rate * frameBytes)); u16(std::uint16_t(frameBytes)); u16(bytesPerSample * 8);
  b.insert(b.end(), {'d', 'a', 't', 'a'}); u32(data);
  return b;
}

// A RIFF/WAVE file: `channels` interleaved 16-bit PCM of a 1 kHz sine at `rate`.
static std::vector<std::uint8_t> makeWav16(int rate, int channels, int frames) {
  auto b = pcmHeader(rate, channels, 2, frames);
  for (int i = 0; i < frames; ++i) {
    const auto sample = std::uint16_t(std::int16_t(std::lround(
        16384.0 * std::sin(2.0 * 3.14159265358979 * 1000.0 * i / rate))));
    for (int c = 0; c < channels; ++c) {
      b.push_back(std::uint8_t(sample));
      b.push_back(std::uint8_t(sample >> 8));
    }
  }
  return b;
}

TEST_CASE("wav") {
  const DecodedAudio a = io::wav::decodeWav(makeWav16(8000, 2, 4000));
  CHECK_MESSAGE((a.ok), "wav: 16-bit stereo decodes");
  CHECK(a.channels == 2);
  REQUIRE(a.samples.size() == 8000);
  CHECK(a.samples[4002] == a.samples[2]);
  CHECK_MESSAGE((a.sampleRate == 8000.0f), "wav: sample rate read from fmt");
  CHECK_MESSAGE((std::fabs(a.duration() - 0.5) < 1e-9), "wav: duration = frames / rate");
  CHECK_MESSAGE((std::fabs(a.samples[2] - 16384.0f / 32768.0f) < 1e-3f),
                "wav: 16-bit scaled to [-1,1]");
  CHECK_MESSAGE((!io::wav::decodeWav({'n', 'o', 'p', 'e'}).ok), "wav: garbage is rejected");
  std::vector<std::uint8_t> trunc = makeWav16(8000, 1, 100);
  trunc.resize(30);
  CHECK_MESSAGE((!io::wav::decodeWav(trunc).ok), "wav: a truncated header is rejected");
}

TEST_CASE("reference WAV decoder preserves samples at four integer PCM widths") {
  for (int bytes : {1, 2, 3, 4}) {
    CAPTURE(bytes);
    auto wav = pcmHeader(24000, 1, bytes, 3);
    const auto midpoint = std::uint32_t{1} << (bytes * 8 - 1);
    for (const auto sample : {std::uint32_t{0} - midpoint / 2, std::uint32_t{0}, midpoint / 2}) {
      const auto encoded = bytes == 1 ? sample + midpoint : sample;
      for (int byte = 0; byte < bytes; ++byte) wav.push_back(std::uint8_t(encoded >> (byte * 8)));
    }
    if (wav.size() % 2) wav.push_back(0);
    const auto decoded = io::wav::decodeWav(wav);
    REQUIRE(decoded.ok);
    CHECK(decoded.samples == std::vector<float>{-0.5f, 0.0f, 0.5f});
    CHECK(decoded.sampleRate == 24000.0f);
    CHECK(decoded.duration() == doctest::Approx(3.0 / 24000));
  }
}

TEST_CASE("sound clip scene") {
  auto clip = std::make_shared<AudioClip>();
  MFString urls;
  for (int i = 0; i < 9; ++i) urls.push_back("bad-" + std::to_string(i) + ".wav");
  urls.push_back("tone.wav");
  clip->setUrl(urls);
  auto snd = std::make_shared<Sound>();
  snd->setSource(clip);

  const std::vector<std::uint8_t> wav = makeWav16(8000, 2, 8000);
  MFString fetched;
  SoundSystem sys(std::make_shared<BuiltinDspBackend>());
  sys.setAssetResolver([&](const std::string &url, extract::AssetKind kind) {
    fetched.push_back(url);
    CHECK_MESSAGE((kind == extract::AssetKind::Audio), "scene: clip fetched as AssetKind::Audio");
    if (url == "tone.wav") return extract::AssetResult::makeReady(wav);
    if (url == urls.front()) return extract::AssetResult::makeReady({'n', 'o', 't', 'e'});
    return extract::AssetResult::makeFailed();
  });
  sys.setAudioDecoder(io::wav::makeWavDecoder());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity()); // listener at the origin facing -Z
  sys.attach(snd.get(), ctx);
  CHECK_MESSAGE((fetched == urls), "scene: the tenth candidate plays after fetch and WAV decoding failures");
  CHECK_MESSAGE((sys.destinationCount() == 1), "scene: Sound owns a stereo destination");

  std::vector<float> lr;
  ctx.process();
  CHECK(clip->getDuration_changed() == doctest::Approx(1.0));
  sys.update(0.0, ctx);
  sys.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
  CHECK_MESSAGE((rmsStereo(lr) < 1e-6), "scene: an inactive AudioClip is silent");

  clip->emitIsActive(true);
  sys.update(0.1, ctx);
  sys.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
  const double level = rmsStereo(lr);
  CHECK_MESSAGE((level > 0.05), "scene: isActive plays the clip (listener inside minFront)");
  std::vector<float> left(lr.size() / 2);
  for (std::size_t i = 0; i < left.size(); ++i) left[i] = lr[2 * i];
  CHECK_MESSAGE((goertzel(left, 1000.0, x3d::test::kImmSR) > 20.0 * goertzel(left, 2500.0, x3d::test::kImmSR)),
                "scene: the decoded 1 kHz tone reaches the output");

  // Move the Sound 5 m down its own +Z (the listener is at the origin): between
  // the ellipsoids, -20 dB * 4/9.
  snd->setLocation(SFVec3f{0, 0, -5});
  sys.update(0.2, ctx);
  sys.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
  const double want = x3d::test::ellipsoidExpected(5.0, 1.0, 10.0);
  CHECK_MESSAGE((std::fabs(rmsStereo(lr) / level - want) < 0.05 * want),
                "scene: Sound.location moves the source through the ellipsoid falloff");

  clip->emitIsPaused(true);
  sys.update(0.3, ctx);
  sys.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
  CHECK_MESSAGE((rmsStereo(lr) < 1e-6), "scene: isPaused silences the clip");
}

TEST_CASE("Full profile: a 30-second PCM WAV clip plays through its final second") {
  constexpr int rate = 8000;
  constexpr int seconds = 30;
  auto wav = makeWav16(rate, 1, seconds * rate);
  // Leave only a tone at the end of the file. Early looping or truncation
  // cannot produce the expected transition from silence to the final tone.
  constexpr int headerBytes = 44;
  std::fill(wav.begin() + headerBytes, wav.begin() + headerBytes + 2 * rate * (seconds - 1),
            std::uint8_t{0});

  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"capacity.wav"});
  auto snd = std::make_shared<Sound>();
  snd->setSource(clip);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.setAssetResolver([&](const std::string &, extract::AssetKind) {
    return extract::AssetResult::makeReady(wav);
  });
  sound.setAudioDecoder(io::wav::makeWavDecoder());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(clip.get(), ctx);
  ctx.addSystem(media);
  sound.attach(snd.get(), ctx);

  std::vector<float> lr;
  for (int t = 0; t <= seconds; ++t) {
    ctx.tick(t);
    sound.update(t, ctx);
    sound.renderStereo(rate, rate, lr);
    INFO("second " << t);
    if (t == seconds - 1)
      CHECK(rmsStereo(lr) > 0.05);
    else
      CHECK(rmsStereo(lr) < 1e-6);
  }
  CHECK_FALSE(clip->getIsActive());
}

TEST_CASE("Immersive Sound plays two active PCM clips in the same block") {
  constexpr int rate = 8000;
  const auto wav = makeWav16(rate, 1, rate);
  auto leftClip = std::make_shared<AudioClip>();
  leftClip->setUrl({"left.wav"});
  leftClip->setLoop(true);
  auto rightClip = std::make_shared<AudioClip>();
  rightClip->setUrl({"right.wav"});
  rightClip->setLoop(true);
  auto left = std::make_shared<Sound>();
  left->setSource(leftClip);
  left->setLocation({-1, 0, 0});
  auto right = std::make_shared<Sound>();
  right->setSource(rightClip);
  right->setLocation({1, 0, 0});

  Scene scene;
  scene.rootNodes = {left, right};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachStandardRuntime(scene, ctx);
  ctx.setViewerWorldPose(Mat4::identity());
  auto sound = std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());
  sound->setAssetResolver([&](const std::string &url, extract::AssetKind) {
    if (url == "left.wav" || url == "right.wav")
      return extract::AssetResult::makeReady(wav);
    return extract::AssetResult::makeFailed();
  });
  sound->setAudioDecoder(io::wav::makeWavDecoder());
  sound->attach(left.get(), ctx);
  sound->attach(right.get(), ctx);
  REQUIRE(sound->destinationCount() == 2);
  sound->setMaxVoices(2);
  ctx.addSystem(sound);
  ctx.tick(0);

  std::vector<MFFloat> blocks;
  sound->renderAllDestinations(80, rate, 2, blocks);
  REQUIRE(blocks.size() == 2);
  CHECK(leftClip->getIsActive());
  CHECK(rightClip->getIsActive());
  REQUIRE(sound->voices().size() == 2);
  for (const auto &voice : sound->voices()) {
    CAPTURE(voice.destination);
    CHECK(voice.playing);
  }
  CHECK(x3d::test::rmsL(blocks[0]) > 0.3);
  CHECK(x3d::test::rmsR(blocks[0]) == 0.0);
  CHECK(x3d::test::rmsL(blocks[1]) == 0.0);
  CHECK(x3d::test::rmsR(blocks[1]) > 0.3);
}

TEST_CASE("AudioClip load FALSE defers reading the url") {
  // §9.3.2: load FALSE defers reading the url content; setting load TRUE
  // reads it on the next update.
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"tone.wav"});
  clip->setLoad(false);
  auto snd = std::make_shared<Sound>();
  snd->setSource(clip);

  const std::vector<std::uint8_t> wav = makeWav16(8000, 1, 8000);
  int fetches = 0;
  SoundSystem sys(std::make_shared<BuiltinDspBackend>());
  sys.setAssetResolver([&](const std::string &, extract::AssetKind) {
    ++fetches;
    return extract::AssetResult::makeReady(wav);
  });
  sys.setAudioDecoder(io::wav::makeWavDecoder());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  sys.attach(snd.get(), ctx);
  clip->emitIsActive(true);
  std::vector<float> lr;
  sys.update(0.0, ctx);
  sys.update(0.1, ctx);
  sys.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
  CHECK_MESSAGE((fetches == 0), "load FALSE: the url is not fetched");
  CHECK_MESSAGE((rmsStereo(lr) < 1e-6), "load FALSE: nothing plays");

  clip->setLoad(true);
  sys.update(0.2, ctx);
  sys.update(0.3, ctx);
  sys.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
  CHECK_MESSAGE((fetches == 1), "load TRUE: the url is fetched once");
  CHECK_MESSAGE((rmsStereo(lr) > 0.05), "load TRUE: the active clip plays");
}

TEST_CASE("AudioClip loads replacement URLs and enters decoded PCM at its current phase") {
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"broken", "first"});
  clip->setPitch(2.0f);
  clip->setLoop(true);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{clip});
  X3DExecutionContext ctx;
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(clip.get(), ctx);
  ctx.addSystem(media);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  std::vector<SFTime> durations;
  ctx.addFieldWriteListener([&](const FieldAddress &field) {
    if (field.node == clip.get() && field.field == "duration_changed")
      durations.push_back(clip->getDuration_changed());
  });
  bool ready = false;
  MFString requested;
  sound.setAssetResolver([&](const std::string &url, extract::AssetKind) {
    requested.push_back(url);
    if (url == "broken") return extract::AssetResult::makeFailed();
    if (!ready) return extract::AssetResult::makePending();
    return extract::AssetResult::makeReady({static_cast<std::uint8_t>(url == "first" ? 1 : 2)});
  });
  sound.setAudioDecoder([](const std::vector<std::uint8_t> &bytes) {
    if (bytes.front() == 1)
      return DecodedAudio{true, {0, .125f, .25f, .375f, .5f, .625f, .75f, .875f}, 8};
    return DecodedAudio{true, {0, 0, 0, 0, 0, 0, 0, 0, -.5f, 0, -.75f, 0, 0, 0, 0, 0}, 8};
  });
  sound.attach(dest.get(), ctx);
  auto blockAt = [&](double now, int frames) {
    ctx.tick(now);
    sound.update(now, ctx);
    ctx.process();
    std::vector<float> out;
    sound.render(frames, 8, out);
    return out;
  };
  CHECK(blockAt(0.0, 1) == MFFloat{0.0f});
  CHECK(clip->getDuration_changed() == -1.0);
  CHECK(requested == MFString{"broken", "first", "broken", "first"});

  ready = true;
  CHECK(blockAt(0.25, 3) == MFFloat{0.5f, 0.75f, 0.0f});
  CHECK(clip->getDuration_changed() == 1.0);
  CHECK(ctx.writeField(clip.get(), "pitch", SFFloat{3}) == FieldWriteResult::Filtered);
  CHECK(clip->getPitch() == 2.0f);
  REQUIRE(ctx.writeField(clip.get(), "url", clip->getUrl()) == FieldWriteResult::Ok);
  ctx.process();
  CHECK(clip->getDuration_changed() == 1.0);

  ready = false;
  REQUIRE(ctx.writeField(clip.get(), "url", MFString{"second"}) == FieldWriteResult::Ok);
  CHECK(blockAt(0.625, 1) == MFFloat{0.0f});
  CHECK(clip->getDuration_changed() == -1.0);
  ready = true;
  CHECK(blockAt(1.5, 2) == MFFloat{-.5f, -.75f});
  CHECK(clip->getDuration_changed() == 2.0);

  REQUIRE(ctx.writeField(clip.get(), "load", SFBool{false}) == FieldWriteResult::Ok);
  CHECK(blockAt(1.75, 1) == MFFloat{0.0f});
  CHECK(clip->getDuration_changed() == -1.0);
  // The pending first load leaves the initial -1 unchanged, so it sends nothing.
  CHECK(durations == std::vector<SFTime>{1.0, -1.0, 2.0, -1.0});
}

TEST_CASE("AudioClip resumes PCM at scene time across skipped audio pulls") {
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"ramp"});
  clip->setPitch(2.0f);
  clip->setLoop(true);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{clip});
  X3DExecutionContext ctx;
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(clip.get(), ctx);
  ctx.addSystem(media);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.setAssetResolver([](const std::string &, extract::AssetKind) {
    return extract::AssetResult::makeReady({1});
  });
  sound.setAudioDecoder([](const std::vector<std::uint8_t> &) {
    return DecodedAudio{true, {0, .125f, .25f, .375f, .5f, .625f, .75f, .875f}, 8};
  });
  sound.attach(dest.get(), ctx);
  const auto advance = [&](double time) {
    ctx.tick(time);
    sound.update(time, ctx);
  };
  const auto render = [&] {
    std::vector<float> out;
    sound.render(1, 8, out);
    REQUIRE(out.size() == 1);
    return out.front();
  };

  advance(0.0);
  advance(0.25);
  CHECK(render() == 0.5f); // First pull starts at PCM frame 4.
  CHECK(render() == 0.75f); // Repeated pulls at the same scene time continue.
  advance(0.75);
  CHECK(render() == 0.5f); // Scene time skipped a block past the loop boundary.
  advance(0.875);
  CHECK(render() == 0.75f); // Scene and audio clocks are now aligned.

  CHECK(ctx.postEvent(clip.get(), "pauseTime", SFTime{1.0}) == FieldWriteResult::Ok);
  advance(1.0);
  REQUIRE(clip->getIsPaused());
  advance(2.125);
  CHECK(render() == 0.0f);
  CHECK(ctx.postEvent(clip.get(), "resumeTime", SFTime{2.25}) == FieldWriteResult::Ok);
  advance(2.25);
  REQUIRE_FALSE(clip->getIsPaused());
  CHECK(render() == 0.0f); // A pause at the loop boundary held PCM frame 0.
  advance(2.625);
  CHECK(render() == 0.75f);
}

TEST_CASE("A pitched non-looping AudioClip renders exactly one PCM cycle") {
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"tone"});
  clip->setPitch(2.0f);
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{clip});
  X3DExecutionContext ctx;
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(clip.get(), ctx);
  ctx.addSystem(media);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  sound.setAssetResolver([](const std::string &, extract::AssetKind) {
    return extract::AssetResult::makeReady({1});
  });
  sound.setAudioDecoder([](const std::vector<std::uint8_t> &) {
    const float diagonal = std::sqrt(0.5f);
    return DecodedAudio{true, {0, diagonal, 1, diagonal, 0, -diagonal, -1, -diagonal}, 8};
  });
  sound.attach(dest.get(), ctx);
  CHECK(ctx.writeField(clip.get(), "pitch", SFFloat{0}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(clip.get(), "pitch", SFFloat{-1}) == FieldWriteResult::Filtered);
  ctx.tick(0.0);
  sound.update(0.0, ctx);
  REQUIRE(clip->getIsActive());
  CHECK(clip->getDuration_changed() == 1.0);
  std::vector<float> out;
  sound.render(5, 8, out);
  CHECK(out == MFFloat{0.0f, 1.0f, 0.0f, -1.0f, 0.0f});
  ctx.tick(0.5);
  CHECK_FALSE(clip->getIsActive());
}

TEST_CASE("autoRefresh decodes the media again and swaps the new Buffer in") {
  // §9.3.2: a refreshed AudioClip, BufferAudioSource url or MovieTexture audio
  // track is fetched again; the Sound's panner is rewired to the new Buffer.
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"tone.wav"});
  clip->setAutoRefresh(1.0);
  auto snd = std::make_shared<Sound>();
  snd->setSource(clip);
  auto bas = std::make_shared<BufferAudioSource>();
  bas->setUrl(MFString{"fallback.wav", "buffer.wav"});
  bas->setAutoRefresh(1.0);
  auto basSound = std::make_shared<Sound>();
  basSound->setChildren(MFNode{bas});
  auto backend = std::make_shared<RecordingBackend>();
  SoundSystem sound(backend);
  int fetches = 0;
  bool pending = false;
  bool useFallback = false;
  MFString bufferFetches;
  sound.setAssetResolver([&](const std::string &url, extract::AssetKind) {
    if (url != "tone.wav") bufferFetches.push_back(url);
    if ((url == "fallback.wav" && !useFallback) || (url == "buffer.wav" && useFallback))
      return extract::AssetResult::makeFailed();
    ++fetches;
    if (pending) return extract::AssetResult::makePending();
    return extract::AssetResult::makeReady(makeWav16(8000, 1, 800 * fetches));
  });
  sound.setAudioDecoder(io::wav::makeWavDecoder());
  X3DExecutionContext ctx;
  auto refresh = std::make_shared<UrlRefreshSystem>();
  for (X3DNode *n : {static_cast<X3DNode *>(clip.get()), static_cast<X3DNode *>(bas.get())})
    refresh->attach(n, ctx);
  ctx.addSystem(refresh);
  sound.attach(snd.get(), ctx);
  sound.attach(basSound.get(), ctx);
  const auto buffers = [&] {
    std::vector<std::pair<NodeHandle, std::size_t>> out;
    for (const auto &c : backend->creates)
      if (c.kind == NodeKind::Buffer) out.emplace_back(c.handle, c.params.samples.size());
    return out;
  };
  const auto feeds = [&](NodeHandle src) {
    return std::count_if(backend->connects.begin(), backend->connects.end(),
                         [src](const auto &c) { return c.src == src; });
  };
  REQUIRE(buffers().size() == 2);
  const NodeHandle firstClip = buffers()[0].first, firstBas = buffers()[1].first;
  ctx.tick(0.0);
  sound.update(0.0, ctx);
  CHECK(fetches == 2);
  ctx.tick(0.5);
  sound.update(0.5, ctx);
  CHECK(fetches == 2);

  ctx.tick(1.0);
  sound.update(1.0, ctx);
  CHECK(fetches == 4);
  const auto after = buffers();
  REQUIRE(after.size() == 4);
  CHECK(after[2].second == 2400); // the content fetched again, not the old PCM
  CHECK(feeds(after[2].first) == 1);
  CHECK(feeds(after[3].first) == 1);
  CHECK(feeds(firstClip) == 0);
  CHECK(feeds(firstBas) == 0);

  // A refresh that is still loading keeps the current Buffer playing.
  pending = true;
  ctx.tick(2.0);
  sound.update(2.0, ctx);
  CHECK(buffers().size() == 4);
  CHECK(feeds(after[2].first) == 1);
  pending = false;
  ctx.tick(2.1);
  sound.update(2.1, ctx);
  CHECK(buffers().size() == 6);
  CHECK(bufferFetches == MFString{"fallback.wav", "buffer.wav", "buffer.wav",
                                  "buffer.wav", "buffer.wav"});

  // A refresh tries the selected URL first, then falls back to other entries.
  useFallback = true;
  bufferFetches.clear();
  ctx.tick(3.0);
  sound.update(3.0, ctx);
  CHECK(bufferFetches == MFString{"buffer.wav", "fallback.wav"});
  CHECK(buffers().size() == 8);
}

TEST_CASE("active pitch stays at activation rate") {
  auto clip = std::make_shared<AudioClip>();
  clip->setUrl(MFString{"tone.wav"});
  auto snd = std::make_shared<Sound>();
  snd->setSource(clip);
  auto backend = std::make_shared<RecordingBackend>();
  SoundSystem sound(backend);
  sound.setAssetResolver([&](const std::string &, extract::AssetKind) {
    return extract::AssetResult::makeReady(makeWav16(8000, 1, 48000));
  });
  sound.setAudioDecoder(io::wav::makeWavDecoder());
  X3DExecutionContext ctx;
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(clip.get(), ctx);
  ctx.addSystem(media);
  sound.attach(snd.get(), ctx);
  ctx.tick(0.0);
  sound.update(0.0, ctx);
  clip->setPitch(3.0f); // direct write cannot change an active clip's playback rate.
  ctx.tick(1.0);
  sound.update(1.0, ctx);
  float rate = -1.0f;
  for (const auto &p : backend->setParams)
    if (p.param == Param::PlaybackRate) rate = p.value;
  CHECK_MESSAGE((rate == 1.0f),
                "scene: active AudioClip retains its activation pitch in the backend");
}

TEST_CASE("movie texture source lifecycle") {
  auto movie = std::make_shared<MovieTexture>();
  const MFString candidates{"bad.mpg", "missing-2.mpg", "missing-3.mpg", "missing-4.mpg",
                            "missing-5.mpg", "missing-6.mpg", "missing-7.mpg", "missing-8.mpg",
                            "missing-9.mpg", "movie.mpg"};
  movie->setUrl(candidates);
  movie->setLoad(false);
  movie->setStartTime(1.0);
  movie->setStopTime(4.0);
  movie->setSpeed(2.0f);
  auto snd = std::make_shared<Sound>();
  snd->setSource(movie);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  MFString fetched;
  sound.setAssetResolver([&](const std::string &url, extract::AssetKind kind) {
    fetched.push_back(url);
    CHECK_MESSAGE((kind == extract::AssetKind::Movie), "movie source resolves as movie media");
    if (url == "bad.mpg") return extract::AssetResult::makeReady({0});
    if (url == "movie.mpg") return extract::AssetResult::makeReady({1});
    return extract::AssetResult::makeFailed();
  });
  sound.setMovieAudioDecoder([](const std::vector<std::uint8_t> &bytes) {
    if (bytes == std::vector<std::uint8_t>{0}) throw std::runtime_error("movie decoder failed");
    DecodedAudio audio;
    audio.ok = true;
    audio.sampleRate = 48000.0f;
    audio.samples.resize(48000);
    for (std::size_t i = 0; i < audio.samples.size(); ++i)
      audio.samples[i] = 0.5f * std::sin(2.0 * 3.141592653589793 * 1000.0 * i / 48000.0);
    return audio;
  });
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity()); // listener at the origin facing -Z
  auto media = std::make_shared<MediaTimeSystem>();
  media->attach(movie.get(), ctx);
  ctx.addSystem(media);
  reportMovieDuration(ctx, *movie, 6.0);
  ctx.process();
  sound.attach(snd.get(), ctx);
  std::vector<float> lr;
  auto levelAt = [&](double t) {
    ctx.tick(t);
    sound.update(t, ctx);
    sound.renderStereo(x3d::test::kImmFrames, x3d::test::kImmSR, lr);
    return rmsStereo(lr);
  };
  CHECK_MESSAGE((levelAt(0.0) < 1e-6), "movie audio is silent before activation");
  CHECK_MESSAGE(fetched.empty(), "load FALSE defers movie audio fetch");
  movie->setLoad(true);
  CHECK_MESSAGE((levelAt(1.0) > 0.05), "movie audio plays while active");
  CHECK_MESSAGE((fetched == candidates), "movie audio tries all ten candidates in order");
  ctx.process();
  CHECK_MESSAGE((movie->getHasSound()), "a decoded audio track sends hasSound TRUE (X3D 4.1)");
  movie->setSpeed(4.0f); // active speed remains captured at 2.
  CHECK_MESSAGE((levelAt(1.5) > 0.05), "movie audio keeps playing after active speed write");
  movie->setPauseTime(2.0);
  CHECK_MESSAGE((levelAt(2.0) < 1e-6), "movie audio pauses with MovieTexture");
  movie->setResumeTime(3.0);
  CHECK_MESSAGE((levelAt(3.0) > 0.05), "movie audio resumes with MovieTexture");
  CHECK_MESSAGE((levelAt(4.0) < 1e-6), "movie audio stops with MovieTexture");
}

// An n-sample ascending ramp: the Buffer node plays it back sample-exactly at
// the output rate when the authored sampleRate matches.
static MFFloat makeRamp(std::size_t n) {
  MFFloat ramp(n);
  for (std::size_t i = 0; i < n; ++i)
    ramp[i] = static_cast<float>(i + 1) / static_cast<float>(n);
  return ramp;
}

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

// ADR-0051 detach: a MovieTexture whose audio is still pending (load FALSE)
// is removed with its Inline and freed; later ticks must not touch it (the
// sanitizer build turns a stale pending entry into a use-after-free report).
TEST_CASE("detach drops pending movie") {
  auto movie = std::make_shared<MovieTexture>();
  movie->setUrl(MFString{"movie.mpg"});
  movie->setLoad(false);
  auto snd = std::make_shared<Sound>();
  snd->setSource(movie);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  int fetches = 0;
  sound.setAssetResolver([&](const std::string &, extract::AssetKind) {
    ++fetches;
    return extract::AssetResult::makeReady({1});
  });
  sound.setMovieAudioDecoder([](const std::vector<std::uint8_t> &) { return DecodedAudio{}; });
  X3DExecutionContext ctx;
  sound.attach(snd.get(), ctx);
  sound.update(0.0, ctx);
  sound.detach(movie.get(), ctx);
  sound.detach(snd.get(), ctx);
  snd->setSource(nullptr);
  movie.reset();  // the unloaded content is freed
  sound.update(1.0, ctx);
  CHECK_MESSAGE((fetches == 0), "a detached pending movie is never retried");
}

TEST_CASE("shared immersive fixtures on the builtin DSP backend") {
  x3d::test::runImmersiveFixtures([] { return std::make_shared<BuiltinDspBackend>(); },
                                  [](bool ok, const char *msg) { CHECK_MESSAGE((ok), msg); });
}
