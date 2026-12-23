#include "MediaTimeSystem.hpp"
#include "SoundSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "immersive_fixtures.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Sound.hpp"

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
using x3d::test::rmsStereo;

TEST_SUITE_BEGIN("sound_movie_texture");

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
      audio.samples[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.141592653589793 * 1000.0 * i / 48000.0));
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

TEST_SUITE_END();
