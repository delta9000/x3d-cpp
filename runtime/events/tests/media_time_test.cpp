#include "doctest/doctest.h"
// media_time_test.cpp — AudioClip and MovieTexture run the
// X3DTimeDependentNode lifecycle (ISO/IEC 19775-1 §8.2.4, §16.4.2, §18.4.6).

#include "MediaTimeSystem.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include <any>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {
bool deq(double a, double b) { return std::fabs(a - b) < 1e-6; }

template <class N> struct Rig {
  std::shared_ptr<N> node = std::make_shared<N>();
  X3DExecutionContext ctx;
  std::shared_ptr<MediaTimeSystem> sys = std::make_shared<MediaTimeSystem>();
  Rig() { ctx.addSystem(sys); sys->attach(node.get(), ctx); }
  bool active() const { return node->X3DTimeDependentNode::getIsActive(); }
  bool paused() const { return node->X3DTimeDependentNode::getIsPaused(); }
  double elapsed() const { return node->X3DTimeDependentNode::getElapsedTime(); }
};
} // namespace

TEST_CASE("media time: AudioClip pass length is duration over pitch") { // AudioClip, known duration 4 s at pitch 2: one pass lasts 2 s.
  Rig<AudioClip> r;
  r.node->emitDuration_changed(4.0);
  r.node->setPitch(2.0f);
  r.node->setStartTime(1.0);
  r.ctx.tick(0.5);
  CHECK_MESSAGE((!r.active()), ("audio: idle before startTime"));
  r.ctx.tick(1.0);
  CHECK_MESSAGE((r.active()), ("audio: isActive TRUE at startTime"));
  r.ctx.tick(2.0);
  CHECK_MESSAGE((r.active() && deq(r.elapsed(), 1.0)), ("audio: elapsedTime counts playback"));
  r.node->setPauseTime(2.5);  // 1.5 s of the 2 s pass played by the pause
  r.ctx.tick(2.5);
  CHECK_MESSAGE((r.paused()), ("audio: pauseTime pauses (isPaused TRUE)"));
  r.node->setResumeTime(3.0);
  r.ctx.tick(3.0);
  CHECK_MESSAGE((!r.paused()), ("audio: resumeTime resumes"));
  r.ctx.tick(3.4);  // 0.5 s left after resuming at 3.0; without the pause it ended at 3.0
  CHECK_MESSAGE((r.active()), ("audio: the paused span does not count toward the pass"));
  r.ctx.tick(3.6);
  CHECK_MESSAGE((!r.active()), ("audio: a non-looping clip stops after duration / pitch"));
}

TEST_CASE("media time: looping AudioClip plays past one pass") { // Looping clip keeps playing past one pass.
  Rig<AudioClip> r;
  r.node->emitDuration_changed(1.0);
  r.node->setLoop(true);
  r.ctx.tick(0.0);
  r.ctx.tick(3.5);
  CHECK_MESSAGE((r.active()), ("audio: loop TRUE keeps the clip active"));
}

TEST_CASE("media time: AudioClip with unknown duration plays until stopTime") { // Unknown duration (-1 before load): plays until stopTime.
  Rig<AudioClip> r;
  r.ctx.tick(0.0);
  r.ctx.tick(100.0);
  CHECK_MESSAGE((r.active()), ("audio: unknown duration plays until stopTime"));
  r.node->setStopTime(150.0);
  r.ctx.tick(151.0);
  CHECK_MESSAGE((!r.active()), ("audio: stopTime stops it"));
}

TEST_CASE("media time: a run from before the session waits for its duration") {
  Rig<AudioClip> r;
  r.ctx.startAt(1000.0);
  r.ctx.tick(1000.0);
  CHECK_MESSAGE(!r.active(), "the run may have ended in the past");

  SUBCASE("the run ended before the session") {
    r.node->emitDuration_changed(4.0);
    r.ctx.tick(1001.0);
    CHECK(!r.active());
  }
  SUBCASE("the run is still going on") {
    r.node->emitDuration_changed(2000.0);
    r.ctx.tick(1001.0);
    CHECK(r.active());
    CHECK(deq(r.elapsed(), 1001.0));
  }
  SUBCASE("a new run starts at once") {
    r.node->setStartTime(1001.0);
    r.ctx.tick(1001.0);
    CHECK(r.active());
  }
  SUBCASE("a loop starts at once") {
    r.node->setLoop(true);
    r.ctx.tick(1001.0);
    CHECK(r.active());
  }
}

TEST_CASE("media time: MovieTexture pass length is duration over speed") { // MovieTexture: duration / speed, disabled nodes never start.
  Rig<MovieTexture> r;
  r.node->emitDuration_changed(6.0);
  r.node->setSpeed(3.0f);
  r.ctx.tick(0.0);
  CHECK_MESSAGE((r.active()), ("movie: isActive TRUE at startTime"));
  r.ctx.tick(2.1);
  CHECK_MESSAGE((!r.active()), ("movie: a pass lasts duration / speed"));
  Rig<MovieTexture> off;
  off.node->setEnabled(false);
  off.ctx.tick(0.0);
  CHECK_MESSAGE((!off.active()), ("movie: enabled FALSE never activates"));
}

TEST_CASE("MovieTexture frame time freezes at pause and after scheduled stop") {
  Rig<MovieTexture> r;
  r.node->setStartTime(1.0);
  r.node->setSpeed(2.0f);
  r.node->setPauseTime(2.0);
  r.node->setStopTime(3.25);
  reportMovieDuration(r.ctx, *r.node, 6.0);
  r.ctx.process();
  const auto frame = [&] { return r.sys->movieFrameTime(*r.node); };
  r.ctx.tick(0);
  CHECK(frame() == 0.0);
  r.ctx.tick(1.5);
  CHECK(frame() == doctest::Approx(1.0));
  r.ctx.tick(2.0);
  REQUIRE(r.paused());
  CHECK(frame() == doctest::Approx(2.0));
  r.ctx.tick(2.25);
  CHECK(frame() == doctest::Approx(2.0));
  r.node->setResumeTime(2.5);
  r.ctx.tick(2.5);
  CHECK_FALSE(r.paused());
  CHECK(frame() == doctest::Approx(2.0));
  r.ctx.tick(3.0);
  CHECK(frame() == doctest::Approx(3.0));
  r.ctx.tick(3.5);
  CHECK_FALSE(r.active());
  CHECK(frame() == doctest::Approx(3.5));
  r.node->setSpeed(-1.0f);
  r.ctx.tick(4.0);
  CHECK(frame() == doctest::Approx(3.5));
}

TEST_CASE("MovieTexture frame time supports reverse, looping and zero speed") {
  Rig<MovieTexture> r;
  r.node->setStartTime(1.0);
  r.node->setSpeed(-2.0f);
  r.node->setLoop(true);
  CHECK(std::isinf(r.sys->movieFrameTime(*r.node)));
  reportMovieDuration(r.ctx, *r.node, 6.0);
  r.ctx.process();
  const auto frame = [&] { return r.sys->movieFrameTime(*r.node); };
  r.ctx.tick(0);
  CHECK(frame() == 6.0);
  r.ctx.tick(1.0);
  CHECK(frame() == 6.0);
  r.ctx.tick(2.0);
  CHECK(frame() == doctest::Approx(4.0));
  r.ctx.tick(4.0);
  CHECK(frame() == 6.0);
  r.node->setLoop(false);
  r.ctx.tick(7.1);
  CHECK_FALSE(r.active());
  CHECK(frame() == 0.0);

  Rig<MovieTexture> still;
  still.node->setSpeed(0.0f);
  reportMovieDuration(still.ctx, *still.node, 6.0);
  still.ctx.tick(0);
  still.ctx.tick(4.0);
  CHECK(still.sys->movieFrameTime(*still.node) == 0.0);
}

TEST_CASE("MovieTexture ignores speed changes while active") {
  Rig<MovieTexture> r;
  r.node->emitDuration_changed(6.0);
  r.node->setSpeed(1.0f);
  r.ctx.tick(0.0);
  REQUIRE(r.active());
  r.ctx.tick(1.0);
  r.ctx.postEvent(r.node.get(), "set_speed", std::any(SFFloat{3.0f}));
  r.ctx.process();
  CHECK(r.node->getSpeed() == 1.0f);
  r.ctx.tick(2.1);
  CHECK(r.active()); // Original six-second cycle must still be playing.
}

TEST_CASE("AudioClip ignores pitch changes while active") {
  Rig<AudioClip> r;
  r.node->emitDuration_changed(6.0);
  r.node->setPitch(1.0f);
  r.ctx.tick(0.0);
  REQUIRE(r.active());
  r.ctx.tick(1.0);
  r.ctx.postEvent(r.node.get(), "set_pitch", std::any(SFFloat{3.0f}));
  r.ctx.process();
  CHECK(r.node->getPitch() == 1.0f);
  r.ctx.tick(2.1);
  CHECK(r.active()); // Original six-second cycle must still be playing.
}

TEST_CASE("MovieTexture duration reports once and a new URL clears the old duration") {
  Rig<MovieTexture> r;
  r.node->setStartTime(20.0);
  CHECK(r.node->getDuration_changed() == -1.0);
  int reports = 0;
  r.ctx.addFieldWriteListener([&](const FieldAddress &field) {
    if (field.node == r.node.get() && field.field == "duration_changed") ++reports;
  });
  reportMovieDuration(r.ctx, *r.node, 6.0);
  reportMovieDuration(r.ctx, *r.node, 6.0);
  r.ctx.process();
  CHECK(reports == 1);
  CHECK(r.node->getDuration_changed() == 6.0);
  REQUIRE(r.ctx.writeField(r.node.get(), "speed", SFFloat{2}) == FieldWriteResult::Ok);
  REQUIRE(r.ctx.writeField(r.node.get(), "pitch", SFFloat{2}) == FieldWriteResult::Ok);
  r.ctx.process();
  CHECK(reports == 1);
  REQUIRE(r.ctx.writeField(r.node.get(), "url", MFString{"other.mpg"}) == FieldWriteResult::Ok);
  r.ctx.process();
  CHECK(reports == 2);
  CHECK(r.node->getDuration_changed() == -1.0);
  reportMovieDuration(r.ctx, *r.node, 2.0);
  r.ctx.process();
  CHECK(reports == 3);
  CHECK(r.node->getDuration_changed() == 2.0);
}

TEST_CASE("MovieTexture emits the known duration when inserted into the runtime") {
  X3DExecutionContext ctx;
  ctx.addSystem(std::make_shared<MediaTimeSystem>());
  auto movie = std::make_shared<MovieTexture>();
  movie->emitDuration_changed(2.5);
  std::vector<SFTime> reported;
  ctx.addFieldWriteListener([&](const FieldAddress &field) {
    if (field.node == movie.get() && field.field == "duration_changed")
      reported.push_back(movie->getDuration_changed());
  });
  ctx.attachNewSubtree(movie.get());
  ctx.process();
  CHECK(reported == std::vector<SFTime>{2.5});
}

TEST_CASE("consumer reported MovieTexture duration drives lifecycle") {
  Rig<MovieTexture> r;
  r.node->setStartTime(1.0);
  r.node->setSpeed(2.0f);
  r.ctx.tick(0.0);
  reportMovieDuration(r.ctx, *r.node, 6.0);
  r.ctx.process();
  CHECK(r.node->getDuration_changed() == 6.0);
  r.ctx.tick(1.0);
  CHECK(r.active());
  r.ctx.tick(3.9);
  CHECK(r.active());
  r.ctx.tick(4.1);
  CHECK_FALSE(r.active());
}
