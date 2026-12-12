#include "AudioBackend.hpp"
#include "MediaTimeSystem.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "WavDecoder.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "immersive_fixtures.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/Sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::goertzel;
using x3d::test::rmsStereo;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_audio_clip");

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

TEST_SUITE_END();
