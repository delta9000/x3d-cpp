// sound_enabled_test.cpp — §16.3 `enabled` on Sound, SpatialSound, the
// channel nodes and PeriodicWave, and §18.4.2 MovieTexture gain and pitch on
// a movie's sound track.
#include "doctest/doctest.h"
#include "MediaTimeSystem.hpp"
#include "SoundSystem.hpp"
#include "X3DSceneBridge.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "tests/dsp_metrics.hpp"

#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/ChannelSelector.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/PeriodicWave.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"

#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test;

namespace {

constexpr float kRate = 48000.0f;
constexpr int kFrames = 4800;

struct Rig {
  Scene scene;
  X3DExecutionContext ctx;
  std::shared_ptr<SoundSystem> sound =
      std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());
  double now = 0.0;

  explicit Rig(MFNode roots) {
    ctx.setViewerWorldPose(Mat4::identity());
    scene.rootNodes = std::move(roots);
    ctx.buildSceneGraph(scene);
    attachStandardRuntime(scene, ctx);
    for (const auto &root : scene.rootNodes) sound->attach(root.get(), ctx);
    ctx.addSystem(sound);
    ctx.tick(now);
  }

  void set(X3DNode *node, const char *field, std::any value) {
    ctx.postEvent(node, field, std::move(value));
    now += 1.0;
    ctx.tick(now);
  }

  std::vector<float> stereo(std::size_t destination = 0) {
    std::vector<float> out;
    sound->renderStereo(kFrames, kRate, out, destination);
    return out;
  }
};

std::shared_ptr<OscillatorSource> oscillator(float frequency) {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(frequency);
  return osc;
}

std::shared_ptr<AudioDestination> destination(MFNode inputs) {
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(std::move(inputs));
  return dest;
}

std::vector<float> ear(const std::vector<float> &stereo, std::size_t channel) {
  std::vector<float> mono;
  for (std::size_t i = channel; i < stereo.size(); i += 2) mono.push_back(stereo[i]);
  return mono;
}

} // namespace

TEST_CASE("a disabled ChannelSelector passes every channel through") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({merger});
  selector->setChannelSelection(1);
  selector->setGain(0.5f);
  Rig rig({destination({selector})});
  auto out = rig.stereo();
  CHECK(goertzel(ear(out, 0), 400.0, kRate) < 1e-5);
  CHECK(goertzel(ear(out, 0), 800.0, kRate) == doctest::Approx(0.5));

  rig.set(selector.get(), "enabled", SFBool{false});
  out = rig.stereo();
  CHECK(goertzel(ear(out, 0), 400.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 0), 800.0, kRate) < 1e-5);
  CHECK(goertzel(ear(out, 1), 800.0, kRate) == doctest::Approx(1.0));
}

TEST_CASE("a disabled ChannelMerger mixes its inputs as a plain connection") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({oscillator(400.0f), oscillator(800.0f)});
  merger->setGain(0.5f);
  Rig rig({destination({merger})});
  auto out = rig.stereo();
  CHECK(goertzel(ear(out, 0), 400.0, kRate) == doctest::Approx(0.5));
  CHECK(goertzel(ear(out, 0), 800.0, kRate) < 1e-5);

  rig.set(merger.get(), "enabled", SFBool{false});
  out = rig.stereo();
  // Both mono tones reach both ears, at unit gain.
  for (std::size_t channel : {0u, 1u}) {
    CHECK(goertzel(ear(out, channel), 400.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(ear(out, channel), 800.0, kRate) == doctest::Approx(1.0));
  }
}

TEST_CASE("a disabled ChannelSplitter sends its whole input to every output") {
  auto stereo = std::make_shared<ChannelMerger>();
  stereo->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({stereo});
  auto left = std::make_shared<Gain>();
  splitter->setOutputs({left});
  Rig rig({destination({left}), splitter});
  auto out = rig.stereo();
  CHECK(goertzel(ear(out, 0), 400.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 0), 800.0, kRate) < 1e-5);

  rig.set(splitter.get(), "enabled", SFBool{false});
  out = rig.stereo();
  CHECK(goertzel(ear(out, 0), 400.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 1), 800.0, kRate) == doctest::Approx(1.0));
}

TEST_CASE("a disabled Sound is silent and holds no voice") {
  auto osc = oscillator(440.0f);
  osc->emitIsActive(true);
  auto sound = std::make_shared<Sound>();
  sound->setChildren(MFNode{osc});
  Rig rig({sound});
  CHECK(rmsStereo(rig.stereo()) > 0.05);

  rig.set(sound.get(), "enabled", SFBool{false});
  CHECK(rmsStereo(rig.stereo()) < 1e-6);
  REQUIRE(rig.sound->voices().size() == 1);
  CHECK_FALSE(rig.sound->voices()[0].enabled);
  CHECK_FALSE(rig.sound->voices()[0].active);

  rig.set(sound.get(), "enabled", SFBool{true});
  CHECK(rmsStereo(rig.stereo()) > 0.05);
}

TEST_CASE("a disabled SpatialSound is silent, at the root and nested") {
  auto osc = oscillator(440.0f);
  osc->emitIsActive(true);
  auto spatial = std::make_shared<SpatialSound>();
  spatial->setChildren({osc});

  SUBCASE("root") {
    Rig rig({spatial});
    CHECK(rmsStereo(rig.stereo()) > 0.05);
    rig.set(spatial.get(), "enabled", SFBool{false});
    CHECK(rmsStereo(rig.stereo()) < 1e-6);
    rig.set(spatial.get(), "enabled", SFBool{true});
    CHECK(rmsStereo(rig.stereo()) > 0.05);
  }
  SUBCASE("inside an AudioDestination") {
    Rig rig({destination({spatial})});
    CHECK(rmsStereo(rig.stereo()) > 0.05);
    rig.set(spatial.get(), "enabled", SFBool{false});
    CHECK(rmsStereo(rig.stereo()) < 1e-6);
  }
}

TEST_CASE("a disabled PeriodicWave leaves its oscillator a sine") {
  constexpr float freq = 200.0f;
  auto wave = std::make_shared<PeriodicWave>();
  wave->setType(PeriodicWaveTypeChoices::SQUARE);
  auto osc = oscillator(freq);
  osc->setPeriodicWave(wave);
  Rig rig({destination({osc})});
  // A square wave carries its third harmonic.
  CHECK(goertzel(ear(rig.stereo(), 0), 3.0 * freq, kRate) > 0.1);

  rig.set(wave.get(), "enabled", SFBool{false});
  auto out = ear(rig.stereo(), 0);
  CHECK(goertzel(out, 3.0 * freq, kRate) < 1e-3);
  CHECK(goertzel(out, freq, kRate) == doctest::Approx(1.0).epsilon(0.01));
}

TEST_CASE("MovieTexture gain scales and pitch speeds up its sound track") {
  constexpr double tone = 1000.0;
  auto movie = std::make_shared<MovieTexture>();
  movie->setUrl(MFString{"movie.mpg"});
  movie->setLoop(true);
  auto sound = std::make_shared<Sound>();
  sound->setSource(movie);

  auto run = [&](float gain, float pitch) {
    movie->setGain(gain);
    movie->setPitch(pitch);
    movie->setStartTime(1.0);
    X3DExecutionContext ctx;
    ctx.setViewerWorldPose(Mat4::identity());
    SoundSystem system(std::make_shared<BuiltinDspBackend>());
    system.setAssetResolver([](const std::string &, extract::AssetKind) {
      return extract::AssetResult::makeReady({1});
    });
    system.setMovieAudioDecoder([](const std::vector<std::uint8_t> &) {
      DecodedAudio audio;
      audio.ok = true;
      audio.sampleRate = kRate;
      audio.samples.resize(48000);
      for (std::size_t i = 0; i < audio.samples.size(); ++i)
        audio.samples[i] = 0.5f * static_cast<float>(std::sin(2.0 * 3.141592653589793 * tone * i / kRate));
      return audio;
    });
    auto media = std::make_shared<MediaTimeSystem>();
    media->attach(movie.get(), ctx);
    ctx.addSystem(media);
    reportMovieDuration(ctx, *movie, 1.0);
    ctx.process();
    system.attach(sound.get(), ctx);
    ctx.tick(1.0);
    system.update(1.0, ctx);
    // set_pitch to an active MovieTexture is ignored (§18.4.2).
    ctx.postEvent(movie.get(), "pitch", std::any(SFFloat{4.0f}));
    ctx.tick(1.1);
    system.update(1.1, ctx);
    CHECK(movie->getPitch() == pitch);
    std::vector<float> out;
    system.renderStereo(kFrames, kRate, out);
    return ear(out, 0);
  };

  const auto unit = run(1.0f, 1.0f);
  const double base = goertzel(unit, tone, kRate);
  REQUIRE(base > 0.1);
  CHECK(goertzel(run(0.25f, 1.0f), tone, kRate) == doctest::Approx(0.25 * base).epsilon(0.01));
  const auto fast = run(1.0f, 2.0f);
  CHECK(goertzel(fast, 2.0 * tone, kRate) == doctest::Approx(base).epsilon(0.01));
  CHECK(goertzel(fast, tone, kRate) < 0.01 * base);
}
