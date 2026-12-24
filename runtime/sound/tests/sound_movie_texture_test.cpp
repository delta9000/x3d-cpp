#include "MediaTimeSystem.hpp"
#include "SoundSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "immersive_fixtures.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::rmsStereo;

TEST_SUITE_BEGIN("sound_movie_texture");

namespace {

PcmTrack track(std::vector<float> interleaved, int channels, float rate) {
  PcmTrack t;
  t.channels = channels;
  t.sampleRate = rate;
  t.frames = interleaved.size() / static_cast<std::size_t>(channels);
  t.read = [pcm = std::move(interleaved), channels](std::size_t first, std::size_t count, float *out) {
    REQUIRE((first + count) * channels <= pcm.size());
    std::copy_n(pcm.begin() + static_cast<std::ptrdiff_t>(first * channels), count * channels, out);
  };
  return t;
}

PcmTrack toneTrack(std::size_t frames) {
  std::vector<float> pcm(frames);
  for (std::size_t i = 0; i < frames; ++i)
    pcm[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.141592653589793 * 1000.0 * i / 48000.0));
  return track(std::move(pcm), 1, 48000.0f);
}

// A movie heard through an AudioDestination, one sample out for each one in.
struct Playback {
  std::shared_ptr<MovieTexture> movie = std::make_shared<MovieTexture>();
  std::shared_ptr<AudioDestination> destination = std::make_shared<AudioDestination>();
  std::shared_ptr<MediaTimeSystem> media = std::make_shared<MediaTimeSystem>();
  X3DExecutionContext ctx;
  SoundSystem sound{std::make_shared<BuiltinDspBackend>()};

  void start(double duration) {
    destination->setChildren({movie});
    media->attach(movie.get(), ctx);
    ctx.addSystem(media);
    reportMovieDuration(ctx, *movie, duration);
    ctx.process();
    sound.attach(destination.get(), ctx);
  }
  std::vector<float> at(double time, int frames, double rate) {
    ctx.tick(time);
    sound.update(time, ctx);
    std::vector<float> out;
    sound.renderStereo(frames, rate, out);
    return out;
  }
};

} // namespace

TEST_CASE("movie texture source lifecycle") {
  auto movie = std::make_shared<MovieTexture>();
  movie->setStartTime(1.0);
  movie->setStopTime(4.0);
  movie->setSpeed(2.0f);
  auto snd = std::make_shared<Sound>();
  snd->setSource(movie);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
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
  CHECK_MESSAGE((levelAt(1.0) < 1e-6), "a movie without a track is silent");
  sound.setMovieTrack(*movie, toneTrack(6 * 48000));
  CHECK_MESSAGE((levelAt(1.1) > 0.05), "movie audio plays while active");
  movie->setSpeed(4.0f); // active speed remains captured at 2.
  CHECK_MESSAGE((levelAt(1.5) > 0.05), "movie audio keeps playing after active speed write");
  movie->setPauseTime(2.0);
  CHECK_MESSAGE((levelAt(2.0) < 1e-6), "movie audio pauses with MovieTexture");
  movie->setResumeTime(3.0);
  CHECK_MESSAGE((levelAt(3.0) > 0.05), "movie audio resumes with MovieTexture");
  CHECK_MESSAGE((levelAt(4.0) < 1e-6), "movie audio stops with MovieTexture");
}

TEST_CASE("A movie track plays from the movie's position, in stereo, and loops with it") {
  Playback p;
  p.movie->setLoop(true);
  p.start(4.0);
  // Three thousand frames: more than one read of the track.
  std::vector<float> pcm(4 * 3000 * 2);
  for (std::size_t i = 0; i < pcm.size(); ++i) pcm[i] = static_cast<float>(i) / 65536.0f;
  (void)p.at(0.0, 1, 3000);
  (void)p.at(3.0, 1, 3000);
  p.sound.setMovieTrack(*p.movie, track(pcm, 2, 3000.0f));
  const auto out = p.at(3.5, 3000, 3000);
  REQUIRE(out.size() == 6000);
  for (std::size_t i = 0; i < out.size(); ++i)
    REQUIRE(out[i] == doctest::Approx(pcm[(10500 * 2 + i) % pcm.size()]).epsilon(1e-6));

  p.sound.setMovieTrack(*p.movie, {});
  for (const float sample : p.at(4.5, 100, 3000)) REQUIRE(sample == 0.0f);
}

TEST_CASE("A movie played backwards reads its track backwards") {
  Playback p;
  p.movie->setSpeed(-1.0f);
  p.start(2.0);
  std::vector<float> pcm(6000);
  for (std::size_t i = 0; i < pcm.size(); ++i) pcm[i] = static_cast<float>(i) / 8192.0f;
  p.sound.setMovieTrack(*p.movie, track(pcm, 1, 3000.0f));
  const auto out = p.at(0.0, 6000, 3000);
  const double unit = out[0] / pcm.back();
  CHECK(unit > 0.5);
  for (std::size_t i = 0; i < pcm.size(); ++i)
    REQUIRE(out[2 * i] == doctest::Approx(unit * pcm[pcm.size() - 1 - i]).epsilon(1e-5));
}

TEST_CASE("Sound rendered ahead in blocks of another size than the ticks is unbroken") {
  Playback p;
  p.start(2.0);
  std::vector<float> pcm(6000);
  for (std::size_t i = 0; i < pcm.size(); ++i) pcm[i] = static_cast<float>(i) / 8192.0f;
  p.sound.setMovieTrack(*p.movie, track(pcm, 1, 3000.0f));
  // A device queue of about 0.1 s, filled 64 frames at a time from a 60 Hz tick.
  std::vector<float> heard;
  for (int tick = 0; tick < 90; ++tick) {
    const double now = tick / 60.0;
    p.ctx.tick(now);
    p.sound.update(now, p.ctx);
    while (heard.size() / 2 < (now + 0.1) * 3000) {
      std::vector<float> block;
      p.sound.renderStereo(64, 3000, block);
      heard.insert(heard.end(), block.begin(), block.end());
    }
  }
  const double unit = heard[2 * 100] / pcm[100];
  CHECK(unit > 0.5);
  for (std::size_t i = 0; i < heard.size() / 2; ++i)
    REQUIRE(heard[2 * i] == doctest::Approx(unit * pcm[i]).epsilon(1e-5));

  // After a gap it catches up with the scene.
  const auto late = p.at(1.9, 10, 3000);
  CHECK(late[0] == doctest::Approx(unit * pcm[5700]).epsilon(1e-5));
}

// ADR-0051 detach: a removed movie keeps neither its track nor a stale Buffer.
TEST_CASE("detach drops a movie's track") {
  auto movie = std::make_shared<MovieTexture>();
  auto snd = std::make_shared<Sound>();
  snd->setSource(movie);
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  sound.attach(snd.get(), ctx);
  const auto held = std::make_shared<int>();
  auto tone = toneTrack(100);
  tone.read = [held, read = tone.read](std::size_t first, std::size_t count, float *out) {
    read(first, count, out);
  };
  sound.setMovieTrack(*movie, std::move(tone));
  sound.update(0.0, ctx);
  sound.detach(movie.get(), ctx);
  sound.detach(snd.get(), ctx);
  CHECK(held.use_count() == 1);
  snd->setSource(nullptr);
  movie.reset(); // the unloaded content is freed
  sound.update(1.0, ctx);
}

TEST_SUITE_END();
