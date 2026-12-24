#include "X3DTimeDependentSystem.hpp"

#include "CoreTypes.hpp"
#include "NodeKind.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace x3d::runtime {

namespace {
constexpr double kMaxCycleIndex = 9007199254740992.0; // 2^53
}

X3DTimeDependentSystem::X3DTimeDependentSystem() = default;

X3DTimeDependentSystem::~X3DTimeDependentSystem() { retireCallbacksBeforeDestruction(); }

void X3DTimeDependentSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  if (!hasNodeKind(node, kKindTimeDependent)) return;
  if (auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node)) {
    // §8.2.4.3's timing filter, once per context this system serves.
    if (filteredContexts_.insert(&ctx).second) {
      auto timing = ctx.guardInputFilter(*this, [this, &ctx](const FieldAddress &addr, const std::any &value) {
        return acceptTimingInput(addr, value, ctx.now());
      });
      ctx.addTimingFilter(std::move(timing));
    }
    state_.try_emplace(tdn);
  }
}

void X3DTimeDependentSystem::beforeDetach(X3DNode *node, X3DExecutionContext &ctx) {
  auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node);
  if (!tdn) return;
  if (auto it = state_.find(tdn); it != state_.end() && it->second.active)
    deactivate(tdn, it->second, ctx);
}

void X3DTimeDependentSystem::detach(X3DNode *node, X3DExecutionContext &) {
  if (auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node))
    state_.erase(tdn);
}

void X3DTimeDependentSystem::update(double now, X3DExecutionContext &ctx) {
  for (auto &[node, st] : state_) {
    advance(node, st, now, ctx);
  }
}

bool X3DTimeDependentSystem::readEnabled(x3d::nodes::X3DTimeDependentNode *node) const {
  (void)node;
  return true; // base x3d::nodes::X3DTimeDependentNode has no `enabled`; default on.
}

bool X3DTimeDependentSystem::readLoop(x3d::nodes::X3DTimeDependentNode *node) const {
  (void)node;
  return false;
}

double X3DTimeDependentSystem::readCycleInterval(x3d::nodes::X3DTimeDependentNode *node) const {
  (void)node;
  return 1.0;
}

void X3DTimeDependentSystem::emitCycleOutputs(x3d::nodes::X3DTimeDependentNode *node, double frac,
                                              double now, double elapsed,
                                              X3DExecutionContext &ctx) {
  (void)node;
  (void)frac;
  (void)now;
  (void)elapsed;
  (void)ctx;
}

void X3DTimeDependentSystem::samplePause(x3d::nodes::X3DTimeDependentNode *, double, double) {}

void X3DTimeDependentSystem::emitCycleTime(x3d::nodes::X3DTimeDependentNode *node, double cycleStart,
                                           X3DExecutionContext &ctx) {
  (void)node;
  (void)cycleStart;
  (void)ctx;
}

void X3DTimeDependentSystem::emitCycleComplete(x3d::nodes::X3DTimeDependentNode *node, double endTime,
                                               std::int64_t completed, X3DExecutionContext &ctx) {
  (void)node;
  (void)endTime;
  (void)completed;
  (void)ctx;
}

bool X3DTimeDependentSystem::acceptTimingInput(const FieldAddress &addr, const std::any &value,
                                               double now) {
  auto *node = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(addr.node);
  auto it = state_.find(node);
  if (it == state_.end() || !it->second.active) return true;
  State &st = it->second;
  // §8.2.4.3: active nodes ignore startTime and stopTime <= startTime.
  if (addr.field == "startTime") {
    // The activation time that activate() itself sent.
    if (const auto *start = std::any_cast<SFTime>(&value);
        st.startTimePosted && start && *start == st.activeStartTime) {
      st.startTimePosted = false;
      return true;
    }
    if (!st.restartAllowed || st.stopInputAt != now) return false;
    st.restartAllowed = false;
  } else if (addr.field == "stopTime") {
    const auto *stop = std::any_cast<SFTime>(&value);
    if (!stop) return true;
    if (*stop <= st.activeStartTime) return false;
    st.stopInputInPast = *stop <= now;
    st.stopInputAt = now;
    st.restartAllowed = *stop == now;
  }
  return true;
}

void X3DTimeDependentSystem::advance(x3d::nodes::X3DTimeDependentNode *node, State &st, double now,
                                     X3DExecutionContext &ctx) {
  const bool enabled = readEnabled(node);
  const bool fresh = st.fresh;
  st.fresh = !enabled;
  // Enabling decides activity from the fields as they now are, as a read does.
  if (fresh) st.completed = false;
  // 8.2.4.3: an active node ignores set_startTime — use the value snapshotted
  // at activation, not the live (possibly ROUTE-mutated) field, so a
  // set_startTime delivered mid-run cannot corrupt the deactivation guard.
  const double startTime = st.active ? st.activeStartTime : node->getStartTime();
  const double stopTime = node->getStopTime();
  // Raw cycle drives the non-looping completion threshold (cycle <= 0 must
  // deactivate after one tick: sinceStart >= cycle is immediately true).
  // gCycle is the divide-by-zero-guarded value used for ALL index / fraction
  // / cycle-start division math.
  const double cycle = readCycleInterval(node);
  const double gCycle = guardCycle(cycle);
  if (st.active && gCycle != st.cycleInterval) {
    // §8.4.1: retain the reached phase when cycleInterval changes.
    if (std::isfinite(gCycle) && std::isfinite(st.cycleInterval)) {
      // Cycles since the current one began. Rebase on that cycle and not on the
      // start of the run: past cycles times the new interval can be so far back
      // that a double no longer resolves a frame.
      double phase = (st.lastCycleTick - st.cycleBase) / st.cycleInterval;
      phase = phase < kMaxCycleIndex ? phase - (st.lastCycleAnnounced - st.baseCycle) : 0.0;
      if (gCycle < phase * st.cycleInterval) {
        // §8.4.1: a new interval shorter than the elapsed cycle completes it.
        st.cycleBase = st.lastCycleTick;
        st.baseCycle = st.lastCycleAnnounced + 1;
      } else {
        st.cycleBase = st.lastCycleTick - phase * gCycle;
        st.baseCycle = st.lastCycleAnnounced;
      }
    }
    st.cycleInterval = gCycle;
  }

  // deactivation: disabled, or a real stopTime has been reached
  if (st.active) {
    const bool stoppedByDisable = !enabled;
    const bool stoppedByStopTime = stopTime > startTime && stopTime <= now;
    // §8.2.4.3: a node "may be restarted while active by sending a
    // set_stopTime event equal to the current time … and a set_startTime
    // event", processed as set_stopTime then set_startTime. Restart in place:
    // it stays active (no isActive `FALSE`/`TRUE` pair in one timestamp) and a new
    // run begins at that instant. The pair usually arrives by
    // ROUTE during a cascade, after this System ran, so it is recognised on
    // the next tick by stopTime == startTime rather than by == now.
    const double liveStart = node->getStartTime();
    // §8.4.1: the final time is the end of the cycle or stopTime, "whichever
    // value is less". A non-looping cycle that ends before a stopTime reached
    // in the same tick completes below, at the cycle end.
    const bool cycleEndsFirst =
        stoppedByStopTime && !st.stopInputInPast && !st.paused && !readLoop(node) &&
        cycle > 0.0 && st.cycleBase + (st.lastCycleAnnounced + 1 - st.baseCycle) * gCycle < stopTime;
    if (!stoppedByDisable && cycleEndsFirst) {
      // fall through to the non-looping completion
    } else if (!stoppedByDisable && stoppedByStopTime && liveStart == stopTime &&
        liveStart > st.activeStartTime) {
      if (st.paused) {
        emit<SFBool>(ctx, node, "isPaused", false);
        st.paused = false;
      }
      st.timeBase = liveStart;
      st.cycleBase = liveStart;
      st.baseCycle = 0;
      st.cycleInterval = gCycle;
      st.lastCycleTick = liveStart;
      st.activeStartTime = liveStart;
      st.lastCycleAnnounced = 0;
      st.stopInputInPast = false;
      emitCycleComplete(node, std::nan(""), 0, ctx);
      emitCycleTime(node, liveStart, ctx);
    } else if (stoppedByDisable || stoppedByStopTime) {
      // Spec 8.4.1: a TimeSensor is guaranteed to generate final time and
      // fraction_changed events. On the disable/stop edge, evaluate and send
      // this tick's continuous outputs (time/fraction_changed/elapsedTime)
      // before isActive=`FALSE`. Skip for paused (frozen) sensors.
      if (!st.paused) {
        // §8.4.1: a scheduled stop is evaluated at stopTime; a past
        // set_stopTime received now is evaluated at the receiving tick.
        const double finalNow = stoppedByDisable ? now
            : st.stopInputInPast ? st.stopInputAt : stopTime;
        const double elapsed = finalNow - st.timeBase;
        // A node that looped before set_loop FALSE is in a later cycle, so
        // its fraction wraps as on the continuous path below.
        const double frac =
            fractionWithBoundary(finalNow - st.cycleBase, gCycle,
                                 readLoop(node) || st.lastCycleAnnounced > 0);
        ctx.postElapsedTime(node, elapsed);
        emitCycleOutputs(node, frac, finalNow, elapsed, ctx);
      }
      deactivate(node, st, ctx);
      return;
    }
  }

  // activation edge
  if (!st.active) {
    // A completed run does not auto-restart: only a new startTime re-arms it
    // (§8.2.4.3). Without this a finished single-shot would re-activate (and
    // re-complete) every tick, churning spurious events and overwriting the
    // frozen final outputs.
    if (st.completed && startTime == st.completedStartTime) return;
    const bool startReached = startTime <= now;
    const bool stopGate = stopTime <= startTime || now < stopTime;
    if (enabled && startReached && stopGate) {
      // §8.2.4.3: "if a node would have become inactive at any time before
      // the reading of the X3D file, no events are generated". A single
      // cycle that ended before the node was read or enabled is such a run.
      if (fresh && !readLoop(node) && cycle > 0.0 && now - startTime > gCycle) {
        st.completed = true;
        st.completedStartTime = startTime;
        return;
      }
      // Whether a run from before the session ended before it too shows only
      // once the media is there.
      if (fresh && !readLoop(node) && startTime < ctx.startedAt() && awaitsCycleInterval(node)) {
        st.fresh = true;
        return;
      }
      // X3D 4.1 §8.2.4: a node "initialized and activated" with loop TRUE first
      // sets startTime to the activation time, so its first cycle begins when
      // the scene does. A start that comes due later keeps its own time.
      const bool startsNow = fresh && !st.activatedOnce && startTime < now && readLoop(node) &&
                             ctx.declaresVersion(*node, {4, 1});
      if (startsNow) {
        st.startTimePosted = true;
        emit<SFTime>(ctx, node, "startTime", static_cast<SFTime>(now));
      }
      activate(node, st, startsNow ? now : startTime, now, cycle, ctx);
      // fall through to emit this tick's outputs
    } else {
      return; // still idle
    }
  }

  // pause / resume edges (only meaningful while active)
  handlePauseResume(node, st, now, ctx);

  if (st.paused) {
    return; // frozen: no continuous outputs while paused
  }

  // non-looping completion: run to the end of the current cycle
  // 8.2.4.3: an active node with loop `FALSE` becomes inactive at the end of the
  // current cycle, not immediately. The current cycle is the one whose start
  // was last announced (st.lastCycleAnnounced): a fresh single-shot is cycle
  // 0; a node that looped then had set_loop `FALSE` finishes whichever cycle it
  // is in. A degenerate cycleInterval <= 0 still completes after one tick.
  const double cycleSinceStart = now - st.cycleBase;
  if (!readLoop(node)) {
    const double endOfCurrentCycle =
        cycle > 0.0 ? (st.lastCycleAnnounced + 1 - st.baseCycle) * gCycle : 0.0;
    if (cycleSinceStart >= endOfCurrentCycle) {
      // Emit the final fraction (1.0) + cycle-boundary elapsed, then
      // deactivate. the final `time` carries the exact cycle boundary
      // (cycleBase + endOfCurrentCycle), not the (possibly overshooting) tick
      // now. The re-activation guard (st.completed) keeps this final value
      // frozen on subsequent ticks.
      const double boundaryNow = st.cycleBase + endOfCurrentCycle;
      const double elapsed = boundaryNow - st.timeBase;
      ctx.postElapsedTime(node, elapsed);
      emitCycleOutputs(node, 1.0, boundaryNow, elapsed, ctx);
      emitCycleComplete(node, boundaryNow, st.lastCycleAnnounced + 1, ctx);
      st.completed = true;
      st.completedStartTime = st.activeStartTime;
      deactivate(node, st, ctx);
      return;
    }
  }

  // cycle boundary detection (loop): announce each new cycle once
  // Index via the guarded cycle (never divide by a raw cycle <= 0).
  const std::int64_t cyclesFromBase = cycleIndexAt(cycleSinceStart, gCycle);
  const std::int64_t cycleIndex = st.baseCycle + cyclesFromBase;
  if (cycleIndex != st.lastCycleAnnounced) {
    const double cycleStart = st.cycleBase + cyclesFromBase * gCycle;
    // The cycles before this one are complete (X3D 4.1 cycleComplete).
    if (cycleIndex > st.lastCycleAnnounced)
      emitCycleComplete(node, cycleStart, cycleIndex, ctx);
    st.lastCycleAnnounced = cycleIndex;
    // cycleTime is the current cycle's start, not the tick's `now`.
    emitCycleTime(node, cycleStart, ctx);
  }

  // continuous outputs, once per tick
  if (st.outputsTick == ctx.tickGeneration() && st.lastCycleTick == now) return;
  st.outputsTick = ctx.tickGeneration();
  // §8.4.1: the fraction is the fractional part of the cycle count. A node
  // that had set_loop FALSE while looping finishes a later cycle, so it
  // wraps like a looping one (completion above ends the run at the boundary).
  const double frac =
      fractionWithBoundary(cycleSinceStart, gCycle,
                           readLoop(node) || st.lastCycleAnnounced > 0);
  const double elapsed = now - st.timeBase;
  ctx.postElapsedTime(node, elapsed);
  emitCycleOutputs(node, frac, now, elapsed, ctx);
  st.lastCycleTick = now;
}

void X3DTimeDependentSystem::activate(x3d::nodes::X3DTimeDependentNode *node, State &st, double startTime,
                                      double now, double cycle, X3DExecutionContext &ctx) {
  st.active = true;
  st.activatedOnce = true;
  st.paused = false;
  st.timeBase = startTime;
  st.cycleBase = startTime;
  st.baseCycle = 0;
  st.cycleInterval = guardCycle(cycle);
  st.lastCycleTick = now;
  st.activeStartTime = startTime;
  st.completed = false;
  st.restartAllowed = false;
  st.stopInputInPast = false;
  st.lastCycleAnnounced = 0;
  const double elapsed = now - startTime;
  const bool loop = readLoop(node);
  // If the single shot completes at its first sample, announce its
  // completion once. A pause at this sample can keep the run active.
  const bool completes = !loop && elapsed >= std::max(0.0, cycle) && !pauseDue(node, now);
  if (!completes) emit<SFBool>(ctx, node, "isActive", true);
  // A late first sample of a looping run announces the current cycle
  // below. Earlier cycles have already elapsed before this timestamp.
  if (loop && cycleIndexAt(elapsed, st.cycleInterval) > 0) return;
  if (!completes) emitCycleComplete(node, std::nan(""), 0, ctx);
  emitCycleTime(node, startTime, ctx);
}

void X3DTimeDependentSystem::deactivate(x3d::nodes::X3DTimeDependentNode *node, State &st,
                                        X3DExecutionContext &ctx) {
  if (st.paused) {
    emit<SFBool>(ctx, node, "isPaused", false);
    st.paused = false;
  }
  st.active = false;
  st.restartAllowed = false;
  st.stopInputInPast = false;
  st.lastCycleAnnounced = -1;
  emit<SFBool>(ctx, node, "isActive", false);
}

bool X3DTimeDependentSystem::pauseDue(const x3d::nodes::X3DTimeDependentNode *node, double now) {
  const double pauseTime = node->getPauseTime();
  return pauseTime > node->getResumeTime() && pauseTime <= now;
}

void X3DTimeDependentSystem::handlePauseResume(x3d::nodes::X3DTimeDependentNode *node, State &st, double now,
                                               X3DExecutionContext &ctx) {
  const double pauseTime = node->getPauseTime();
  const double resumeTime = node->getResumeTime();

  if (!st.paused) {
    // Pause when pauseTime is in (resumeTime, now]. (pauseTime > resumeTime
    // disambiguates a stale pauseTime that has since been superseded.)
    if (pauseDue(node, now)) {
      st.paused = true;
      st.pausedAt = now;
      st.lastCycleTick = now;
      samplePause(node, fractionWithBoundary(now - st.cycleBase, st.cycleInterval,
                                             readLoop(node) || st.lastCycleAnnounced > 0),
                  now - st.timeBase);
      emit<SFBool>(ctx, node, "isPaused", true);
      // §8.2.4.4: pauseTime_changed at the pause edge, "with the timestamp
      // indicating when pausing occurred" — the simulation time now, not the
      // authored field value. Emitting the inputOutput on its
      // canonical name fans out to its *_changed ROUTEs.
      emit<SFTime>(ctx, node, "pauseTime", static_cast<SFTime>(now));
    }
  } else {
    // Resume when resumeTime is in (pauseTime, now]. §8.2.4.4 requires
    // resumeTime strictly greater than pauseTime (symmetric with the strict
    // pause guard above), so resumeTime == pauseTime must not resume.
    if (resumeTime <= now && resumeTime > pauseTime) {
      st.paused = false;
      // Shift the time base forward by the paused span so elapsed/fraction
      // continue from where they froze (exclude the paused interval).
      const double pausedSpan = now - st.pausedAt;
      st.timeBase += pausedSpan;
      st.cycleBase += pausedSpan;
      st.lastCycleTick += pausedSpan;
      emit<SFBool>(ctx, node, "isPaused", false);
      // §8.2.4.4: resumeTime_changed "reporting the simulation time when the
      // node was resumed"  — now, as at the pause edge.
      emit<SFTime>(ctx, node, "resumeTime", static_cast<SFTime>(now));
    }
  }
}

double X3DTimeDependentSystem::guardCycle(double cycle) { return cycle > 0.0 ? cycle : 1.0; }

std::int64_t X3DTimeDependentSystem::cycleIndexAt(double since, double cycle) {
  const double q = std::floor(since / cycle);
  if (!(q > 0.0)) return 0;
  return static_cast<std::int64_t>(std::min(q, kMaxCycleIndex));
}

double X3DTimeDependentSystem::fractionAt(double sinceStart, double cycle, bool loop) {
  const double c = guardCycle(cycle);
  double f = sinceStart / c;
  if (loop) {
    // Wrap into [0,1). A quotient past the double range has no fraction left.
    f = std::isfinite(f) ? f - std::floor(f) : 0.0;
  } else if (f < 0.0) {
    f = 0.0;
  } else if (f > 1.0) {
    f = 1.0;
  }
  return f;
}

double X3DTimeDependentSystem::fractionWithBoundary(double sinceStart, double gCycle, bool loop) {
  const double f = fractionAt(sinceStart, gCycle, loop);
  if (f == 0.0 && sinceStart > 0.0) {
    return 1.0;
  }
  return f;
}

} // namespace x3d::runtime
