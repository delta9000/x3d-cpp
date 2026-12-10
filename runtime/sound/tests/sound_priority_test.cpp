// sound_priority_test.cpp — §16.2.2 voice selection: Sound and SpatialSound
// priority, startTime and listener level rank the active voices, and
// SoundSystem::setMaxVoices silences those that do not fit.
#include "doctest/doctest.h"
#include "SoundSystem.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "tests/dsp_metrics.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"

#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {

constexpr float kRate = 48000.0f;
constexpr int kFrames = 2048;

struct Voice {
  std::shared_ptr<OscillatorSource> osc;
  std::shared_ptr<Sound> sound;
};

// A Sound playing a tone at `location` (the listener is at the origin).
Voice voice(float priority, double startTime, SFVec3f location = {0, 0, 0}, bool active = true) {
  Voice v;
  v.osc = std::make_shared<OscillatorSource>();
  v.osc->setStartTime(startTime);
  v.osc->emitIsActive(active);
  v.sound = std::make_shared<Sound>();
  v.sound->setChildren(MFNode{v.osc});
  v.sound->setPriorityUnchecked(priority);
  v.sound->setLocation(location);
  return v;
}

double level(SoundSystem &sys, std::size_t destination) {
  std::vector<float> lr;
  sys.renderStereo(kFrames, kRate, lr, destination);
  return x3d::test::rmsStereo(lr);
}

const SoundVoice &voiceOf(const SoundSystem &sys, const X3DNode *node) {
  for (const SoundVoice &v : sys.voices())
    if (v.node == node) return v;
  FAIL("no voice for the node");
  return sys.voices().front();
}

} // namespace

TEST_CASE("voices rank by priority, then recency above 0.5, then level") {
  SoundSystem sys(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  Voice low = voice(0.2f, 0.0);
  Voice older = voice(0.9f, 5.0);
  Voice newer = voice(0.9f, 8.0);
  Voice far = voice(0.2f, 0.0, SFVec3f{0, 0, 5}); // between the ellipsoids: quieter
  Voice idle = voice(1.0f, 0.0, {0, 0, 0}, false);
  for (Voice *v : {&low, &older, &newer, &far, &idle}) sys.attach(v->sound.get(), ctx);
  sys.update(10.0, ctx);

  const auto &voices = sys.voices();
  REQUIRE(voices.size() == 5);
  CHECK(voices[0].node == newer.sound.get());
  CHECK(voices[1].node == older.sound.get());
  CHECK(voices[2].node == low.sound.get());
  CHECK(voices[3].node == far.sound.get());
  CHECK(voices[4].node == idle.sound.get()); // inactive voices rank last
  CHECK(voices[2].level > voices[3].level);
  CHECK(voices[0].startTime == 8.0);
  CHECK_FALSE(voices[4].active);
  // No limit: every active voice plays.
  for (std::size_t i = 0; i < 4; ++i) CHECK(voices[i].playing);
  CHECK_FALSE(voices[4].playing);
}

TEST_CASE("setMaxVoices silences the voices that rank out, until they rank in") {
  SoundSystem sys(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  Voice high = voice(0.8f, 0.0);
  Voice low = voice(0.1f, 0.0);
  sys.attach(high.sound.get(), ctx);
  sys.attach(low.sound.get(), ctx);
  sys.setMaxVoices(1);
  CHECK(sys.maxVoices() == 1);
  sys.update(1.0, ctx);

  const SoundVoice &h = voiceOf(sys, high.sound.get());
  const SoundVoice &l = voiceOf(sys, low.sound.get());
  CHECK(h.playing);
  CHECK_FALSE(l.playing);
  CHECK(level(sys, h.destination) > 0.05);
  CHECK(level(sys, l.destination) < 1e-6);

  // The high-priority voice stops: the low one takes its place.
  high.osc->emitIsActive(false);
  sys.update(2.0, ctx);
  CHECK(voiceOf(sys, low.sound.get()).playing);
  CHECK(level(sys, voiceOf(sys, low.sound.get()).destination) > 0.05);

  // Lifting the limit plays both again.
  high.osc->emitIsActive(true);
  sys.setMaxVoices(0);
  sys.update(3.0, ctx);
  CHECK(level(sys, voiceOf(sys, high.sound.get()).destination) > 0.05);
  CHECK(level(sys, voiceOf(sys, low.sound.get()).destination) > 0.05);
}

TEST_CASE("High-priority recency ties use attenuated intensity under a voice budget") {
  SoundSystem sys(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  Voice oldest = voice(0.9f, 0.0);
  Voice far = voice(0.9f, 1.0, {0, 0, 5.5f});
  Voice near = voice(0.9f, 1.0);
  near.sound->setIntensity(0.4f);
  for (Voice *v : {&oldest, &far, &near}) sys.attach(v->sound.get(), ctx);
  sys.setMaxVoices(2);
  // Subtracting startTime from this clock would round both cue ages to one number.
  sys.update(0x1p54, ctx);

  const auto &voices = sys.voices();
  REQUIRE(voices.size() == 3);
  CHECK(voices[0].node == near.sound.get());
  CHECK(voices[0].level == doctest::Approx(0.4));
  CHECK(voices[1].node == far.sound.get());
  CHECK(voices[1].level == doctest::Approx(0.316227766));
  CHECK(voices[2].node == oldest.sound.get());
  CHECK(level(sys, voiceOf(sys, near.sound.get()).destination) > 0.05);
  CHECK(level(sys, voiceOf(sys, far.sound.get()).destination) > 0.05);
  CHECK(level(sys, voiceOf(sys, oldest.sound.get()).destination) == 0.0);

  // A classic Sound's media source supplies the recency key even when a
  // newer graph child is supplying its current audio.
  near.sound->setSource(std::make_shared<AudioClip>());
  sys.update(0x1p54, ctx);
  CHECK(sys.voices()[0].node == far.sound.get());
  CHECK(sys.voices()[1].node == oldest.sound.get());
  CHECK(sys.voices()[2].node == near.sound.get());
  CHECK(sys.voices()[2].startTime == 0.0);
  CHECK(level(sys, voiceOf(sys, near.sound.get()).destination) == 0.0);
}

TEST_CASE("SpatialSound priority ranks with Sound priority") {
  SoundSystem sys(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  ctx.setViewerWorldPose(Mat4::identity());
  Voice sound = voice(0.3f, 0.0);
  auto osc = std::make_shared<OscillatorSource>();
  osc->emitIsActive(true);
  auto spatial = std::make_shared<SpatialSound>();
  spatial->setChildren(MFNode{osc});
  spatial->setPriorityUnchecked(0.6f);
  spatial->setLocation(SFVec3f{0, 0, -1});
  sys.attach(sound.sound.get(), ctx);
  sys.attach(spatial.get(), ctx);
  sys.setMaxVoices(1);
  sys.update(1.0, ctx);
  REQUIRE(sys.voices().size() == 2);
  CHECK(sys.voices()[0].node == spatial.get());
  CHECK(sys.voices()[0].playing);
  CHECK(sys.voices()[0].level > 0.0);
  CHECK_FALSE(sys.voices()[1].playing);
  CHECK(level(sys, sys.voices()[1].destination) < 1e-6);
}

TEST_CASE("voices at priority exactly 0.5 get no recency preference; just above 0.5 they do") {
  // Returns true when the older, louder voice ranks first. Recency would put
  // the newer, quieter voice first; level would put the older voice first.
  auto olderRanksFirst = [](float priority) {
    SoundSystem sys(std::make_shared<BuiltinDspBackend>());
    X3DExecutionContext ctx;
    ctx.setViewerWorldPose(Mat4::identity());
    Voice older = voice(priority, 0.0);                    // at the listener, started first
    Voice newer = voice(priority, 8.0, SFVec3f{0, 0, 5});  // quieter, started later
    sys.attach(older.sound.get(), ctx);
    sys.attach(newer.sound.get(), ctx);
    sys.update(10.0, ctx);

    const auto &voices = sys.voices();
    REQUIRE(voices.size() == 2);
    // Level breaks the tie at or below 0.5; above 0.5 recency overrides level.
    if (priority > 0.5f) CHECK(voices[0].level < voices[1].level);
    else CHECK(voices[0].level > voices[1].level);
    return voices[0].node == older.sound.get();
  };

  CHECK(olderRanksFirst(0.4f));   // below 0.5: level decides
  CHECK(olderRanksFirst(0.5f));   // exactly 0.5 is not above 0.5: level decides
  CHECK_FALSE(olderRanksFirst(0.51f)); // above 0.5: recency decides
}
