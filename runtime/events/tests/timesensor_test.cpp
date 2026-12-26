#include "doctest/doctest.h"
// timesensor_test.cpp
// Clock-edge-case tests for the full TimeSensor / X3DTimeDependentNode
// lifecycle (TimeSensorSystem over X3DTimeDependentSystem). Each test drives a
// clock via X3DExecutionContext::tick(now) and reads the emitted outputs back
// off the node getters (the cascade applies each outputOnly emit thunk during
// the tick, so
// getIsActive/getFraction_changed/getTime/getCycleTime/getElapsedTime/getIsPaused
// reflect the value posted that tick).
// Covered edges:
//   - enabled=false: no activation, no outputs.
//   - start gating: idle until startTime is crossed.
//   - single-shot (loop=false): completion emits fraction 1, then deactivates.
//   - looping wrap: fraction wraps; cycleTime pulses once per cycle boundary.
//   - stopTime: a stopTime in (startTime, now] deactivates early.
//   - pause/resume: elapsedTime/fraction exclude the paused span; isPaused
//   edges.
//   - cycleInterval <= 0 guard: non-looping sensor deactivates after one tick.

#include "TimeSensorSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/TimeSensor.hpp"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
constexpr double kEps = 1e-6;
bool deq(double a, double b) { return std::fabs(a - b) <= kEps; }

// isActive/isPaused are inherited from both X3DSensorNode and
// X3DTimeDependentNode on TimeSensor; the runtime lifecycle (and the reflected
// emit thunk) drive the X3DTimeDependentNode copy, so read it explicitly.
bool active(const std::shared_ptr<TimeSensor> &ts) {
  return ts->X3DTimeDependentNode::getIsActive();
}
bool paused(const std::shared_ptr<TimeSensor> &ts) {
  return ts->X3DTimeDependentNode::getIsPaused();
}

// Build a context wiring a TimeSensorSystem over one sensor.
struct Rig {
  std::shared_ptr<TimeSensor> ts = std::make_shared<TimeSensor>();
  X3DExecutionContext ctx;
  std::shared_ptr<TimeSensorSystem> sys = std::make_shared<TimeSensorSystem>();

  Rig() {
    ctx.addSystem(sys);
    sys->attach(ts.get(), ctx);
  }
};

// enabled=false: nothing happens
TEST_CASE("timesensor: disabled emits nothing") {
  Rig r;
  r.ts->setEnabled(false);
  r.ts->setCycleInterval(1.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);

  r.ctx.tick(0.5);
  CHECK_MESSAGE((active(r.ts) == false), ("disabled: never becomes active"));
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.0)), ("disabled: fraction stays at default 0"));

  r.ctx.tick(2.0);
  CHECK_MESSAGE((active(r.ts) == false), ("disabled: still inactive after ticks"));
}

// start gating: idle until startTime
TEST_CASE("timesensor: start gating") {
  Rig r;
  r.ts->setCycleInterval(2.0);
  r.ts->setStartTime(10.0);
  r.ts->setLoop(true);

  r.ctx.tick(5.0);
  CHECK_MESSAGE((active(r.ts) == false), ("before startTime: inactive"));

  r.ctx.tick(10.0);
  CHECK_MESSAGE((active(r.ts) == true), ("at startTime: active"));
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.0)), ("at startTime: fraction 0"));
  CHECK_MESSAGE((deq(r.ts->getCycleTime(), 10.0)), ("at startTime: cycleTime pulse == now"));

  r.ctx.tick(11.0);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.5)), ("1s into 2s cycle: fraction 0.5"));
  CHECK_MESSAGE((deq(r.ts->getTime(), 11.0)), "time output == now");
}

// single-shot (loop=false): completes and deactivates
TEST_CASE("timesensor: single shot completion") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(false);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("single-shot: active at start"));

  r.ctx.tick(0.25);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.25)), ("single-shot: f=0.25"));

  r.ctx.tick(0.75);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.75)), ("single-shot: f=0.75"));
  CHECK_MESSAGE((active(r.ts) == true), ("single-shot: still active mid-cycle"));

  // At/after cycleInterval the sensor emits a final fraction of 1 and stops.
  r.ctx.tick(1.0);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 1.0)), ("single-shot: final fraction == 1"));
  CHECK_MESSAGE((active(r.ts) == false), "single-shot: deactivates at end");

  // Further ticks do nothing (it stays inactive; startTime not re-crossed).
  r.ctx.tick(2.0);
  CHECK_MESSAGE((active(r.ts) == false), ("single-shot: stays inactive after end"));
}

// looping wrap + cycleTime pulses
TEST_CASE("timesensor: looping wrap and cycletime") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("loop: active at start"));
  CHECK_MESSAGE((deq(r.ts->getCycleTime(), 0.0)), ("loop: cycleTime pulse at start (t=0)"));

  r.ctx.tick(0.5);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.5)), ("loop: f=0.5 in cycle 0"));
  CHECK_MESSAGE((deq(r.ts->getCycleTime(), 0.0)), ("loop: no new cycleTime pulse mid-cycle (still 0)"));

  // Cross into cycle 1 at t=1.5 -> fraction wraps to 0.5, cycleTime pulses.
  // cycleTime == time at the beginning of the current cycle
  // startTime + 1*cycleInterval == 1.0 (not the tick's now=1.5).
  r.ctx.tick(1.5);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.5)), ("loop: fraction wraps to 0.5 in cycle 1"));
  CHECK_MESSAGE((deq(r.ts->getCycleTime(), 1.0)),
        "loop: cycleTime == cycle-1 start (1.0), not the tick now");

  // Stay in cycle 1: cycleTime must not pulse again.
  r.ctx.tick(1.75);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.75)), ("loop: f=0.75 in cycle 1"));
  CHECK_MESSAGE((deq(r.ts->getCycleTime(), 1.0)), ("loop: cycleTime unchanged within cycle 1"));

  // Cross into cycle 2. cycleTime == startTime + 2*cycleInterval == 2.0.
  r.ctx.tick(2.25);
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.25)), ("loop: fraction wraps to 0.25 in cycle 2"));
  CHECK_MESSAGE((deq(r.ts->getCycleTime(), 2.0)),
        "loop: cycleTime == cycle-2 start (2.0), not the tick now");
}

// stopTime early stop
TEST_CASE("timesensor: stoptime deactivates") {
  Rig r;
  r.ts->setCycleInterval(10.0);
  r.ts->setStartTime(0.0);
  r.ts->setStopTime(3.0);
  r.ts->setLoop(true);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("stopTime: active at start"));

  r.ctx.tick(2.0);
  CHECK_MESSAGE((active(r.ts) == true), ("stopTime: active before stopTime"));
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 0.2)), ("stopTime: f=0.2 at t=2"));

  // stopTime (3) <= now (3): deactivate.
  r.ctx.tick(3.0);
  CHECK_MESSAGE((active(r.ts) == false), ("stopTime: deactivates at stopTime"));
}

// pause / resume: elapsed/fraction exclude the paused span
TEST_CASE("timesensor: pause resume") {
  Rig r;
  r.ts->setCycleInterval(100.0); // long, non-wrapping window
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("pause: active at start"));

  r.ctx.tick(2.0);
  CHECK_MESSAGE((deq(r.ts->getElapsedTime(), 2.0)), ("pause: elapsed=2 before pause"));
  CHECK_MESSAGE((paused(r.ts) == false), ("pause: not paused yet"));

  // Pause at t=3 (pauseTime in (resumeTime=0, now]).
  r.ts->setPauseTime(3.0);
  r.ctx.tick(3.0);
  CHECK_MESSAGE((paused(r.ts) == true), ("pause: isPaused true at pauseTime"));

  // While paused, elapsed must not advance (held at the pre-pause value).
  r.ctx.tick(5.0);
  CHECK_MESSAGE((paused(r.ts) == true), ("pause: still paused at t=5"));
  CHECK_MESSAGE((deq(r.ts->getElapsedTime(), 2.0)), ("pause: elapsed frozen at 2 during pause"));

  // Resume at t=6: paused span was [3,6] = 3s, which is excluded.
  r.ts->setResumeTime(6.0);
  r.ctx.tick(6.0);
  CHECK_MESSAGE((paused(r.ts) == false), ("resume: isPaused false at resumeTime"));

  // At t=8: wall time since start = 8, minus 3s paused = 5s elapsed.
  r.ctx.tick(8.0);
  CHECK_MESSAGE((deq(r.ts->getElapsedTime(), 5.0)), ("resume: elapsed excludes paused span (5s)"));
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 5.0 / 100.0)),
        "resume: fraction tracks unpaused elapsed");
}

// cycleInterval <= 0 guard (non-looping deactivates after one tick)
TEST_CASE("timesensor: zero cycle interval guard") {
  Rig r;
  r.ts->setCycleInterval(0.0); // invalid interval; the runtime completes it immediately
  r.ts->setStartTime(0.0);
  r.ts->setLoop(false);

  // A shot that completes immediately publishes its final state.
  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == false), ("zero-cycle: non-looping deactivates after one tick"));
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 1.0)),
        "zero-cycle: emits final fraction 1");
}

// set_startTime ignored while active
TEST_CASE("timesensor: set starttime ignored while active") {
  Rig r;
  r.ts->setCycleInterval(10.0);
  r.ts->setStartTime(0.0); // stopTime stays at its default 0
  r.ts->setLoop(true);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn4: active at start"));
  r.ctx.tick(5.0);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn4: active mid-cycle"));

  // A ROUTE delivers set_startTime to an earlier time while the node is active.
  // Per 8.2.4.3 this must be ignored. With a live per-tick re-read it flips the
  // deactivation guard (stopTime 0 > startTime -5) and spuriously deactivates.
  r.ts->setStartTime(-5.0);
  r.ctx.tick(6.0);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn4: set_startTime while active is ignored (no spurious deactivate)"));
}

// loop=`FALSE` finishes the current cycle; final time at boundary
TEST_CASE("timesensor: loop false finishes current cycle") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn3: active at start"));
  r.ctx.tick(3.5);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn3: active after 3.5 cycles"));

  // loop -> `FALSE` mid cycle 3: must run to the end of the current cycle (4.0),
  // not deactivate on the next tick.
  r.ts->setLoop(false);
  r.ctx.tick(3.7);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn3: still active mid current cycle after loop=FALSE"));

  // Tick past the boundary (4.0): deactivates with a final fraction of 1.
  r.ctx.tick(4.3);
  CHECK_MESSAGE((active(r.ts) == false), ("tdn3: deactivates at end of current cycle, not immediately"));
  CHECK_MESSAGE((deq(r.ts->getFraction_changed(), 1.0)), "tdn3: final fraction == 1");
}

// resume requires resumeTime strictly > pauseTime (§8.2.4.4)
TEST_CASE("timesensor: resume requires strict greater") {
  Rig r;
  r.ts->setCycleInterval(100.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn6: active at start"));
  r.ts->setPauseTime(3.0);
  r.ctx.tick(3.0);
  CHECK_MESSAGE((paused(r.ts) == true), ("tdn6: paused at pauseTime"));

  // resumeTime == pauseTime must not resume (spec requires resumeTime >
  // pauseTime, strict — symmetric with the strict pause guard).
  r.ts->setResumeTime(3.0);
  r.ctx.tick(4.0);
  CHECK_MESSAGE((paused(r.ts) == true), ("tdn6: resumeTime == pauseTime does not resume (strict >)"));
}

// pauseTime_changed and resumeTime_changed fire at the pause and
// resume transitions (§8.2.4.4). Routed to a sink node's SFTime fields.
TEST_CASE("timesensor: pause resume changed events") {
  Rig r;
  r.ts->setCycleInterval(100.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);

  auto sink = std::make_shared<TimeSensor>();
  r.ctx.addRoute(FieldAddress{r.ts.get(), "pauseTime_changed"},
                 FieldAddress{sink.get(), "startTime"});
  r.ctx.addRoute(FieldAddress{r.ts.get(), "resumeTime_changed"},
                 FieldAddress{sink.get(), "stopTime"});

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("tdn1/2: active at start"));

  r.ts->setPauseTime(3.0);
  r.ctx.tick(3.0);
  CHECK_MESSAGE((paused(r.ts) == true), ("tdn1: paused at pauseTime"));
  CHECK_MESSAGE((deq(sink->getStartTime(), 3.0)), ("tdn1: pauseTime_changed fired on pause (routed value == pauseTime)"));

  r.ts->setResumeTime(6.0);
  r.ctx.tick(6.0);
  CHECK_MESSAGE((paused(r.ts) == false), ("tdn2: resumed at resumeTime"));
  CHECK_MESSAGE((deq(sink->getStopTime(), 6.0)), ("tdn2: resumeTime_changed fired on resume (routed value == resumeTime)"));
}

// + re-activation guard: a completed single-shot stays inactive on
//     later ticks (no auto-restart), and its final time is the exact cycle
//     boundary, not the overshooting tick now.
TEST_CASE("timesensor: no reactivation after completion") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(false);

  r.ctx.tick(0.0);
  CHECK_MESSAGE((active(r.ts) == true), ("reactivation: active at start"));

  // Tick past the boundary (1.0): completes. Final time == boundary 1.0.
  r.ctx.tick(1.3);
  CHECK_MESSAGE((active(r.ts) == false), ("reactivation: inactive after completion"));
  CHECK_MESSAGE((deq(r.ts->getTime(), 1.0)), ("tdn7: final time == cycle boundary 1.0, not tick now 1.3"));

  // A later tick (startTime unchanged) must not re-activate / re-emit.
  r.ctx.tick(5.0);
  CHECK_MESSAGE((active(r.ts) == false), ("reactivation: stays inactive on later ticks"));
  CHECK_MESSAGE((deq(r.ts->getTime(), 1.0)), ("reactivation: time frozen at completion (no spurious re-activation)"));

  // Setting a new startTime does restart it.
  r.ts->setStartTime(10.0);
  r.ctx.tick(10.0);
  CHECK_MESSAGE((active(r.ts) == true), ("reactivation: a new startTime re-activates"));
}

} // namespace


// X3D 4.1 §8.4.1: cycleCount is 0 at startTime and counts completed cycles;
// cycleComplete/cycleCompleteTime are sent at the end of each cycle.
TEST_CASE("timesensor: 4.1 cycle completion outputs (looping)") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);
  r.ts->emitCycleCount(SFInt32{-1}); // sentinel: the start must send 0

  r.ctx.tick(0.0);
  CHECK(r.ts->getCycleCount() == 0);
  CHECK(r.ts->getCycleComplete() == false);

  r.ctx.tick(0.5);
  CHECK(r.ts->getCycleCount() == 0);

  r.ctx.tick(1.2);
  CHECK(r.ts->getCycleCount() == 1);
  CHECK(r.ts->getCycleComplete() == true);
  CHECK(deq(r.ts->getCycleCompleteTime(), 1.0));

  // Several boundaries in one tick: one event with the latest count and end.
  r.ctx.tick(3.5);
  CHECK(r.ts->getCycleCount() == 3);
  CHECK(deq(r.ts->getCycleCompleteTime(), 3.0));
}

TEST_CASE("timesensor: 4.1 cycle completion outputs (single shot, stop)") {
  Rig r;
  r.ts->setCycleInterval(2.0);
  r.ts->setStartTime(10.0);
  r.ctx.tick(10.0);
  CHECK(r.ts->getCycleCount() == 0);
  r.ctx.tick(12.5);
  CHECK(active(r.ts) == false);
  CHECK(r.ts->getCycleCount() == 1);
  CHECK(r.ts->getCycleComplete() == true);
  CHECK(deq(r.ts->getCycleCompleteTime(), 12.0));

  // A stop cuts the cycle short: no completion, and a new run starts at 0.
  Rig s;
  s.ts->setCycleInterval(2.0);
  s.ts->setStartTime(0.0);
  s.ts->setLoop(true);
  s.ctx.tick(0.0);
  s.ctx.tick(2.5);
  CHECK(s.ts->getCycleCount() == 1);
  s.ts->setStopTime(3.0);
  s.ctx.tick(3.5);
  CHECK(active(s.ts) == false);
  CHECK(s.ts->getCycleCount() == 1);
  CHECK(deq(s.ts->getCycleCompleteTime(), 2.0));
  s.ts->setStartTime(5.0);
  s.ctx.tick(5.0);
  CHECK(active(s.ts) == true);
  CHECK(s.ts->getCycleCount() == 0);
}

TEST_CASE("timesensor: a scheduled stop counts whole cycles through the stop instant") {
  for (bool loop : {false, true}) {
    for (double stop : {0.75, 1.0, 1.25, 3.0, 3.25}) {
      for (double tick : {stop, 4.5}) {
        INFO("loop=" << loop << ", stopTime=" << stop << ", tick=" << tick);
        Rig r;
        r.ts->setCycleInterval(1.0);
        r.ts->setLoop(loop);
        r.ts->setStopTime(stop);
        r.ctx.tick(0.0);
        r.ctx.tick(tick);
        CHECK_FALSE(active(r.ts));
        const double end = loop || stop < 1.0 ? stop : 1.0;
        const int completed = static_cast<int>(end);
        CHECK(r.ts->getTime() == end);
        CHECK(r.ts->getElapsedTime() == end);
        CHECK(r.ts->getFraction_changed() == (end == completed ? 1.0 : end - completed));
        CHECK(r.ts->getCycleCount() == completed);
        CHECK(r.ts->getCycleComplete() == (completed > 0));
        if (completed) CHECK(r.ts->getCycleCompleteTime() == completed);
      }
    }
  }
}

TEST_CASE("timesensor: decimal boundaries and their immediate neighbours agree on cycle and fraction") {
  Rig r;
  constexpr double interval = 0.1;
  r.ts->setCycleInterval(interval);
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  // Division rounds up at 3, down at 43, and onto the integer for a
  // neighbouring tick at 9 and 17. Only the boundary itself ends the cycle.
  for (int i : {3, 6, 9, 12, 17, 43}) {
    CAPTURE(i);
    const double boundary = i * interval;
    r.ctx.tick(std::nextafter(boundary, 0.0));
    CHECK(r.ts->getCycleCount() == i - 1);
    CHECK(r.ts->getFraction_changed() == 1.0f); // rounds to 1 as SFFloat
    r.ctx.tick(boundary);
    CHECK(r.ts->getCycleCount() == i);
    CHECK(r.ts->getCycleTime() == boundary);
    CHECK(r.ts->getCycleCompleteTime() == boundary);
    CHECK(r.ts->getFraction_changed() == 1.0f);
    r.ctx.tick(std::nextafter(boundary, boundary + 1.0));
    CHECK(r.ts->getCycleCount() == i);
    CHECK(r.ts->getFraction_changed() > 0.0f);
    CHECK(r.ts->getFraction_changed() < 1e-12f);
  }
}

// §4.4.8.3: a tick re-runs Systems until its cascade settles. The continuous
// outputs go out once per tick, to observers and ROUTEs alike, while a sensor a
// ROUTE starts during that cascade still runs in the same tick.
TEST_CASE("timesensor: continuous outputs once per tick across the settle loop") {
  Rig r;
  r.ts->setCycleInterval(4.0);
  r.ts->setLoop(true);
  auto second = std::make_shared<TimeSensor>();
  second->setCycleInterval(4.0);
  second->setStartTime(100.0);
  r.sys->attach(second.get(), r.ctx);
  auto sink = std::make_shared<Material>(); // ROUTE target
  r.ctx.addRoute({r.ts.get(), "cycleTime"}, {second.get(), "startTime"});
  r.ctx.addRoute({r.ts.get(), "fraction_changed"}, {sink.get(), "set_transparency"});
  int fraction = 0, time = 0, elapsed = 0, secondFraction = 0, routed = 0;
  r.ctx.observe(r.ts.get(), "fraction_changed", [&](const auto &) { ++fraction; });
  r.ctx.observe(r.ts.get(), "time", [&](const auto &) { ++time; });
  r.ctx.observe(r.ts.get(), "elapsedTime", [&](const auto &) { ++elapsed; });
  r.ctx.observe(second.get(), "fraction_changed", [&](const auto &) { ++secondFraction; });
  r.ctx.observe(sink.get(), "transparency", [&](const auto &) { ++routed; });
  for (int i = 1; i <= 3; ++i) {
    fraction = time = elapsed = secondFraction = routed = 0;
    r.ctx.tick(i * 0.1);
    CHECK(fraction == 1);
    CHECK(time == 1);
    CHECK(elapsed == 1);
    CHECK(routed == 1);
    CHECK(secondFraction == 1); // started by the ROUTE in tick 1, same tick
  }
  CHECK(active(r.ts));
  CHECK(second->X3DTimeDependentNode::getIsActive());
}

// §8.2.4.3/§8.4.1: loop FALSE mid-run finishes the current (later) cycle; its
// fraction stays the fractional part of the cycle count until the boundary.
TEST_CASE("timesensor: loop false in a later cycle keeps the cycle fraction") {
  Rig r;
  r.ts->setCycleInterval(2.0);
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  r.ctx.tick(2.5);
  CHECK(deq(r.ts->getFraction_changed(), 0.25));
  r.ts->setLoop(false);
  r.ctx.tick(3.0);
  CHECK(active(r.ts));
  CHECK(deq(r.ts->getFraction_changed(), 0.5));
  r.ctx.tick(3.5);
  CHECK(deq(r.ts->getFraction_changed(), 0.75));
  r.ctx.tick(4.25);
  CHECK_FALSE(active(r.ts));
  CHECK(deq(r.ts->getFraction_changed(), 1.0));
}

// A cycleInterval far below the tick spacing completes more cycles than any
// integer holds; cycleTime must stay the current cycle's start, not wrap.
TEST_CASE("timesensor: a tiny cycleInterval keeps cycleTime and cycleCount in range") {
  Rig r;
  r.ts->setCycleInterval(1e-300);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  r.ctx.tick(1.0);
  CHECK(active(r.ts));
  CHECK(r.ts->getCycleTime() >= 0.0);
  CHECK(r.ts->getCycleTime() <= 1.0);
  CHECK(r.ts->getCycleCount() >= 0);
  CHECK(r.ts->getFraction_changed() >= 0.0f);
  CHECK(r.ts->getFraction_changed() <= 1.0f);
}

TEST_CASE("continuous clock samples pass each output through the input filters in order") {
  Rig r;
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  std::vector<std::string> filtered, written;
  r.ctx.addInputFilter([&](const FieldAddress &address, const std::any &) {
    filtered.push_back(address.field);
    return address.field != "time";
  });
  r.ctx.addFieldWriteListener([&](const FieldAddress &address) {
    written.push_back(address.field);
  });
  r.ctx.tick(0.25);
  CHECK(filtered == std::vector<std::string>{"elapsedTime", "time", "fraction_changed"});
  CHECK(written == std::vector<std::string>{"elapsedTime", "fraction_changed"});
  CHECK(r.ts->getTime() == 0.0);
  CHECK(r.ts->getFraction_changed() == 0.25f);
}

// Past cycles must not scale the new phase origin: at an epoch clock they would
// put it so far back that a double no longer resolves a frame.
TEST_CASE("timesensor: a longer cycleInterval after many cycles keeps its resolution") {
  Rig r;
  const double t0 = 1.7e9;
  r.ts->setCycleInterval(1e-6);
  r.ts->setStartTime(0.0);
  r.ts->setLoop(true);
  r.ctx.tick(t0);
  r.ts->setCycleInterval(1000.0);
  for (int i = 1; i <= 5; ++i) {
    r.ctx.tick(t0 + i);
    CHECK(std::fabs(r.ts->getFraction_changed() - i / 1000.0) < 2e-6);
  }
  CHECK(std::fabs(r.ts->getCycleTime() - t0) < 0.01);
  // The next boundary and the end of the run follow the new interval.
  r.ctx.tick(t0 + 1001.0);
  CHECK(std::fabs(r.ts->getCycleTime() - (t0 + 1000.0)) < 0.01);
  r.ts->setLoop(false);
  r.ctx.tick(t0 + 1999.0);
  CHECK(active(r.ts));
  r.ctx.tick(t0 + 2000.5);
  CHECK_FALSE(active(r.ts));
}

TEST_CASE("timesensor: a cycleInterval change while paused keeps the cycles run before the pause") {
  // The pause lands in cycle 1, whose start no tick has announced yet.
  for (double interval : {0.1, 1.0, 2.0, 16.0}) {
    CAPTURE(interval);
    Rig r;
    r.ts->setCycleInterval(1.0);
    r.ts->setLoop(true);
    r.ctx.tick(0.0);
    r.ctx.tick(0.5);
    r.ts->setPauseTime(1.25);
    r.ctx.tick(1.25);
    CHECK(paused(r.ts));
    r.ts->setCycleInterval(interval);
    r.ctx.tick(1.5);
    CHECK(r.ts->getCycleCount() == 0);
    CHECK(r.ts->getCycleTime() == 0.0);
    r.ts->setResumeTime(2.0);
    r.ctx.tick(2.0);
    // A shorter interval completes cycle 1 as well. Otherwise the
    // unannounced boundary must keep its timestamp from before the pause.
    CHECK(r.ts->getCycleCount() == (interval < 0.25 ? 2 : 1));
    CHECK(r.ts->getFraction_changed() == (interval < 0.25 ? 0.0f : 0.25f));
    CHECK(deq(r.ts->getCycleCompleteTime(), interval < 0.25 ? 2.0 : 1.0));
    CHECK(deq(r.ts->getCycleTime(), r.ts->getCycleCompleteTime()));
  }
}

TEST_CASE("timesensor: a new interval during pause cannot backdate a completed cycle") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  r.ctx.tick(0.5);
  r.ts->setPauseTime(1.25);
  r.ctx.tick(1.25);
  REQUIRE(paused(r.ts));
  r.ts->setCycleInterval(16.0);
  r.ctx.tick(1.5);
  r.ts->setCycleInterval(8.0);
  r.ctx.tick(1.75);
  r.ts->setResumeTime(2.0);
  r.ctx.tick(2.0);
  CHECK(r.ts->getCycleCount() == 1);
  CHECK(deq(r.ts->getFraction_changed(), 0.25));
  // Cycle 1 ended before the pause and the interval change.
  CHECK(deq(r.ts->getCycleCompleteTime(), 1.0));
  CHECK(deq(r.ts->getCycleTime(), 1.0));
  // Six seconds left at resume. A tick past stopTime still uses the
  // scheduled boundary and counts it only once.
  r.ts->setStopTime(8.0);
  r.ctx.tick(8.25);
  CHECK_FALSE(active(r.ts));
  CHECK(r.ts->getCycleCount() == 2);
  CHECK(deq(r.ts->getCycleCompleteTime(), 8.0));
  CHECK(deq(r.ts->getTime(), 8.0));
  CHECK(deq(r.ts->getElapsedTime(), 7.25));
}

TEST_CASE("timesensor: turning off loop while paused finishes the actual current cycle") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  r.ctx.tick(0.5);
  r.ts->setPauseTime(2.25);
  r.ctx.tick(2.25);
  REQUIRE(paused(r.ts));
  r.ts->setCycleInterval(4.0);
  r.ctx.tick(2.5);
  r.ts->setLoop(false);
  r.ctx.tick(2.75);
  r.ts->setResumeTime(3.0);
  r.ctx.tick(3.0);
  CHECK(active(r.ts));
  CHECK(deq(r.ts->getTime(), 3.0));
  CHECK(deq(r.ts->getElapsedTime(), 2.25));
  CHECK(deq(r.ts->getFraction_changed(), 0.25));
  CHECK(r.ts->getCycleCount() == 2);
  CHECK(deq(r.ts->getCycleCompleteTime(), 2.0));
  CHECK(deq(r.ts->getCycleTime(), 2.0));
  // At resume, 3/4 of the new four-second interval remains.
  r.ctx.tick(6.0);
  CHECK_FALSE(active(r.ts));
  CHECK(r.ts->getCycleCount() == 3);
  CHECK(deq(r.ts->getCycleCompleteTime(), 6.0));
  CHECK(deq(r.ts->getElapsedTime(), 5.25));
}

TEST_CASE("timesensor: a late pause cannot revive an expired single shot") {
  for (double pause : {1.0, 2.25}) {
    CAPTURE(pause);
    Rig r;
    r.ts->setCycleInterval(1.0);
    r.ts->setLoop(false);
    r.ts->setPauseTime(pause);
    r.ctx.tick(0.0);
    r.ctx.tick(0.5);
    r.ctx.tick(pause);
    CHECK_FALSE(active(r.ts));
    CHECK_FALSE(paused(r.ts));
    CHECK(r.ts->getCycleCount() == 1);
    CHECK(deq(r.ts->getTime(), 1.0));
    // The interval change must not rebase an already finished clock.
    r.ts->setCycleInterval(4.0);
    r.ctx.tick(2.5);
    r.ts->setResumeTime(3.0);
    r.ctx.tick(3.0);
    CHECK_FALSE(active(r.ts));
    CHECK(deq(r.ts->getTime(), 1.0));
    CHECK(deq(r.ts->getElapsedTime(), 1.0));
    CHECK(deq(r.ts->getCycleCompleteTime(), 1.0));
  }
}

TEST_CASE("timesensor: an earlier pause shifts a single shot's end past resume") {
  Rig r;
  r.ts->setCycleInterval(1.0);
  r.ts->setLoop(false);
  r.ts->setPauseTime(0.75);
  r.ctx.tick(0.0);
  r.ctx.tick(0.75);
  REQUIRE(paused(r.ts));
  r.ts->setResumeTime(3.0);
  r.ctx.tick(3.0);
  CHECK(active(r.ts));
  CHECK(deq(r.ts->getElapsedTime(), 0.75));
  r.ctx.tick(3.5);
  CHECK_FALSE(active(r.ts));
  CHECK(deq(r.ts->getTime(), 3.25));
  CHECK(deq(r.ts->getElapsedTime(), 1.0));
}

TEST_CASE("timesensor: a denormal cycleInterval still sends a finite fraction") {
  Rig r;
  r.ts->setCycleInterval(1e-310);
  r.ts->setLoop(true);
  r.ctx.tick(0.0);
  r.ctx.tick(1.0);
  CHECK(r.ts->getFraction_changed() == 1.0f);
  r.ts->setCycleInterval(4.0);
  r.ctx.tick(2.0);
  CHECK(r.ts->getFraction_changed() == 0.25f);
}

// X3D 4.1 §8.4.1: fraction_changed is 1 minus the fraction of the cycle.
TEST_CASE("timesensor: reverse sends one minus the fraction") {
  Rig r;
  r.ts->setCycleInterval(4.0);
  r.ts->setReverse(true);
  r.ctx.tick(0.0);
  CHECK(r.ts->getFraction_changed() == 1.0f);
  r.ctx.tick(1.0);
  CHECK(r.ts->getFraction_changed() == 0.75f);
  r.ts->setReverse(false); // takes effect on the next sample
  r.ctx.tick(2.0);
  CHECK(r.ts->getFraction_changed() == 0.5f);
  r.ts->setReverse(true);
  r.ctx.tick(5.0);
  CHECK(r.ts->getFraction_changed() == 0.0f); // the end of a reversed run
  CHECK_FALSE(active(r.ts));
}

namespace {
struct Loaded {
  X3DDocument doc;
  X3DExecutionContext ctx;
  std::vector<double> starts;
  Loaded(const std::string &version, const std::string &fields)
      : doc(codec::parseDocument("<X3D profile='Full' version='" + version + "'><Scene><TimeSensor " +
                                 fields + "/></Scene></X3D>")) {
    ctx.buildSceneGraph(doc.scene);
    attachStandardRuntime(doc.scene, ctx);
    ctx.addFieldWriteListener([this](const FieldAddress &a) {
      if (a.field == "startTime") starts.push_back(sensor().getStartTime());
    });
  }
  TimeSensor &sensor() { return dynamic_cast<TimeSensor &>(*doc.scene.rootNodes.at(0)); }
};
} // namespace

TEST_CASE("timesensor: a decimal stop at the cycle end with a nonzero start sends completion once") {
  // 1.2 - 1.0 rounds below 0.2, but 1.0 + 0.2 is exactly the stop.
  for (const std::string loop : {"true", "false"}) {
    CAPTURE(loop);
    Loaded s("4.1", "startTime='1' cycleInterval='0.2' stopTime='1.2' loop='" + loop + "'");
    int completions = 0;
    s.ctx.addFieldWriteListener([&](const FieldAddress &a) {
      if (a.field == "cycleComplete") ++completions;
    });
    s.ctx.tick(1.0);
    s.ctx.tick(1.2);
    s.ctx.tick(1.5);
    CHECK(completions == 1);
    CHECK(s.sensor().getCycleCount() == 1);
    CHECK(s.sensor().getCycleCompleteTime() == 1.2);
    CHECK(s.sensor().getFraction_changed() == 1.0f);
    CHECK_FALSE(s.sensor().X3DTimeDependentNode::getIsActive());
  }
}

// X3D 4.1 §8.2.4: a node activated with loop TRUE starts at its activation time.
TEST_CASE("timesensor: a looping sensor in a 4.1 file starts its first cycle on activation") {
  Loaded s("4.1", "loop='true' cycleInterval='4'");
  s.ctx.tick(1001.0);
  CHECK(s.sensor().getStartTime() == 1001.0);
  CHECK(s.starts == std::vector<double>{1001.0});
  CHECK(s.sensor().getFraction_changed() == 0.0f);
  CHECK(s.sensor().getCycleTime() == 1001.0);
  s.ctx.tick(1002.0);
  CHECK(s.sensor().getFraction_changed() == 0.25f);
  CHECK(s.sensor().getElapsedTime() == doctest::Approx(1.0));
  // An active sensor still ignores a startTime it did not send.
  s.ctx.postEvent(&s.sensor(), "startTime", std::any(SFTime{1001.5}));
  s.ctx.tick(1003.0);
  CHECK(s.sensor().getStartTime() == 1001.0);
  CHECK(s.sensor().getFraction_changed() == 0.5f);
}

TEST_CASE("timesensor: the 4.1 start rule leaves other sensors alone") {
  SUBCASE("a 4.0 file keeps its startTime") {
    Loaded s("4.0", "loop='true' cycleInterval='4'");
    s.ctx.tick(1001.0);
    CHECK(s.starts.empty());
    CHECK(s.sensor().getFraction_changed() == 0.25f);
  }
  SUBCASE("a start that comes due later keeps its time") {
    Loaded s("4.1", "loop='true' cycleInterval='4' startTime='10'");
    s.ctx.tick(0.0);
    s.ctx.tick(11.0);
    CHECK(s.starts.empty());
    CHECK(s.sensor().getFraction_changed() == 0.25f);
  }
  SUBCASE("a sensor that does not loop never starts from a past time") {
    Loaded s("4.1", "cycleInterval='4'");
    s.ctx.tick(1001.0);
    CHECK(s.starts.empty());
  }
}
