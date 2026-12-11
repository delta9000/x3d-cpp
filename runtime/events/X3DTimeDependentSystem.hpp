// X3DTimeDependentSystem.hpp
// Reusable time-dependent lifecycle (x3d::nodes::X3DTimeDependentNode) as a System base.
// Implements the X3D clock state machine shared by every time-dependent node
// (TimeSensor, media and sound systems): enabled
// gating, startTime/stopTime activation, loop + cycle accounting, and
// pause/resume with elapsed-time freezing. Concrete systems (see
// TimeSensorSystem) supply the per-tick fraction/cycle outputs; this base owns
// the activation/pause/deactivation edges and the elapsed-time clock.
// State lives in the System keyed by node pointer — never on the node (the
// node + reflection FieldTable stays the source of truth; outputs flow back
// onto the node's outputOnly fields through the cascade). All writes go through
// ctx.postPhysicalEvent(node, "<x3dName>", value) so downstream ROUTEs fire in the same
// timestamp.
#ifndef X3D_RUNTIME_TIME_DEPENDENT_SYSTEM_HPP
#define X3D_RUNTIME_TIME_DEPENDENT_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "NodeKind.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include "CoreTypes.hpp"

namespace x3d::runtime {


/**
 * @brief Base System implementing the x3d::nodes::X3DTimeDependentNode clock lifecycle.
 * @details Time-driven: `attach` enrolls a node; `update(now, ctx)` runs the
 *          per-node state machine each tick. The base owns the edges common to
 *          every time-dependent node — activation gating
 *          (enabled/startTime/stopTime), pause/resume, deactivation, and the
 *          elapsed-time clock (which excludes paused spans). A derived system
 *          overrides `emitCycleOutputs` to produce its node-specific continuous
 *          outputs (TimeSensor: fraction_changed/time/cycleTime) and may
 *          override `enabled`/`loop`/timing reads if its node spells them
 *          differently. Outputs are only emitted on change for edge-triggered
 *          fields (isActive/isPaused/cycleTime); continuous fields are emitted
 *          every active, unpaused tick.
 */
class X3DTimeDependentSystem : public System {
public:
  ~X3DTimeDependentSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindTimeDependent)) return;
    if (auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node)) {
      // §8.2.4.3's timing filter, once per context this system serves.
      if (filteredContexts_.insert(&ctx).second) {
        auto timing = ctx.guardInputFilter(*this, [this, &ctx](const FieldAddress &addr, const std::any &value) {
          return acceptTimingInput(addr, value, ctx.now());
        });
        ctx.addInputFilter([timing = std::move(timing)](const FieldAddress &addr, const std::any &value) mutable {
          const std::string_view field = addr.field;
          return (field != "startTime" && field != "stopTime") || timing(addr, value);
        });
      }
      state_.emplace(tdn, State{});
    }
  }

  // An active node that leaves the scene reports isActive FALSE (and isPaused
  // FALSE when paused) in the removal timestamp.
  void beforeDetach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node);
    if (!tdn) return;
    if (auto it = state_.find(tdn); it != state_.end() && it->second.active)
      deactivate(tdn, it->second, ctx);
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node))
      state_.erase(tdn);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    for (auto &[node, st] : state_) {
      advance(node, st, now, ctx);
    }
  }

protected:
  /**
   * @brief Per-node lifecycle state. Held in the system, never on the node.
   */
  struct State {
    bool active = false;
    bool paused = false;
    // Effective start of the current activation, shifted by paused spans for
    // elapsedTime. cycleBase tracks the fraction separately.
    double timeBase = 0.0;
    double cycleBase = 0.0;
    double cycleInterval = 1.0;
    double lastCycleTick = 0.0;
    double pausedAt = 0.0;
    double stopInputAt = 0.0;
    bool restartAllowed = false;
    bool stopInputInPast = false;
    // startTime snapshotted at activation. While active, the spec (8.2.4.3)
    // requires set_startTime events to be ignored.
    double activeStartTime = 0.0;
    // True once the node completed its run (single-shot end / loop-end). A
    // completed node must not auto-restart until a new startTime is set
    // (§8.2.4.3); the activation gate skips while startTime == completedStartTime.
    bool completed = false;
    double completedStartTime = 0.0;
    // Index of the cycle whose start was last announced via cycleTime, so each
    // cycle boundary emits exactly one cycleTime pulse.
    std::int64_t lastCycleAnnounced = -1;
    // No enabled evaluation has seen this node yet: it was just read, or it is
    // disabled. A run that ended before then generates no events (§8.2.4.3).
    bool fresh = true;
    // The tick whose continuous outputs were last sent. A tick re-runs update()
    // until its cascade settles (§4.4.8.3); the outputs go out once per tick.
    std::uint64_t outputsTick = ~std::uint64_t{0};
  };

  // timing reads (overridable for nodes that spell these differently)
  virtual bool readEnabled(x3d::nodes::X3DTimeDependentNode *node) const {
    (void)node;
    return true; // base x3d::nodes::X3DTimeDependentNode has no `enabled`; default on.
  }
  virtual bool readLoop(x3d::nodes::X3DTimeDependentNode *node) const {
    (void)node;
    return false;
  }
  virtual double readCycleInterval(x3d::nodes::X3DTimeDependentNode *node) const {
    (void)node;
    return 1.0;
  }
  /**
   * @brief Derived hook: emit the node's continuous outputs for this tick.
   * @param frac    Cycle fraction in [0,1] (already loop-wrapped / clamped).
   * @param elapsed Active+unpaused seconds since activation.
   * @details Called only while active and not paused. The base has already
   *          emitted isActive/cycleTime/elapsedTime edges; derived systems add
   *          fraction_changed/time (TimeSensor) etc. elapsedTime is emitted by
   *          the base, so a derived system need not re-emit it.
   */
  virtual void emitCycleOutputs(x3d::nodes::X3DTimeDependentNode *node, double frac,
                                double now, double elapsed,
                                X3DExecutionContext &ctx) {
    (void)node;
    (void)frac;
    (void)now;
    (void)elapsed;
    (void)ctx;
  }

  // Sample the pause edge without emitting the continuous ROUTE outputs.
  virtual void samplePause(x3d::nodes::X3DTimeDependentNode *, double, double) {}

  /**
   * @brief Derived hook: emit a cycleTime pulse at a cycle boundary.
   * @param cycleStart The time at the beginning of the cycle just entered
   *                   (== startTime + cycleIndex*cycleInterval; == startTime at
   *                   activation). This is the value the spec requires for the
   *                   cycleTime event — not the tick's current `now`.
   * @details Called by the base each time a new cycle starts (including the
   *          very first, at activation). Default no-op; TimeSensor emits its
   *          cycleTime outputOnly here.
   */
  virtual void emitCycleTime(x3d::nodes::X3DTimeDependentNode *node, double cycleStart,
                             X3DExecutionContext &ctx) {
    (void)node;
    (void)cycleStart;
    (void)ctx;
  }

  /**
   * @brief Derived hook: a cycle ended. `endTime` is the time the cycle ended
   *        (cycle start + cycleInterval) and `completed` the number of cycles
   *        completed since the run started. Called at each loop boundary (once
   *        per tick, with the count after the last boundary crossed) and when
   *        a non-looping run finishes its cycle; never when a stop or disable
   *        cuts a cycle short. A run start (activation or restart in place)
   *        calls it with `completed` 0 and a NaN `endTime`, before the first
   *        cycleTime. Default no-op; TimeSensor emits its X3D 4.1 cycleComplete,
   *        cycleCompleteTime and cycleCount outputs here.
   */
  virtual void emitCycleComplete(x3d::nodes::X3DTimeDependentNode *node, double endTime,
                                 std::int64_t completed, X3DExecutionContext &ctx) {
    (void)node;
    (void)endTime;
    (void)completed;
    (void)ctx;
  }

  // Post an outputOnly via the cascade (writes the node field + fans out).
  template <typename T>
  static void emit(X3DExecutionContext &ctx, X3DNode *node,
                   const std::string &field, T value) {
    ctx.postPhysicalEvent(node, field, std::any(value));
  }

private:
  bool acceptTimingInput(const FieldAddress &addr, const std::any &value,
                         double now) {
    auto *node = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(addr.node);
    auto it = state_.find(node);
    if (it == state_.end() || !it->second.active) return true;
    State &st = it->second;
    // §8.2.4.3: active nodes ignore startTime and stopTime <= startTime.
    if (addr.field == "startTime") {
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


  void advance(x3d::nodes::X3DTimeDependentNode *node, State &st, double now,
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
        const double cycles = (st.lastCycleTick - st.cycleBase) / st.cycleInterval;
        const double elapsedCycle = (cycles - st.lastCycleAnnounced) * st.cycleInterval;
        // §8.4.1: a new interval shorter than the elapsed cycle completes it.
        st.cycleBase = gCycle < elapsedCycle
            ? st.lastCycleTick - (st.lastCycleAnnounced + 1) * gCycle
            : st.lastCycleTick - cycles * gCycle;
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
          cycle > 0.0 && st.cycleBase + (st.lastCycleAnnounced + 1) * gCycle < stopTime;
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
          emit<SFTime>(ctx, node, "elapsedTime",
                       static_cast<SFTime>(elapsed));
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
        activate(node, st, startTime, now, cycle, ctx);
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
          cycle > 0.0 ? (st.lastCycleAnnounced + 1) * gCycle : 0.0;
      if (cycleSinceStart >= endOfCurrentCycle) {
        // Emit the final fraction (1.0) + cycle-boundary elapsed, then
        // deactivate. the final `time` carries the exact cycle boundary
        // (cycleBase + endOfCurrentCycle), not the (possibly overshooting) tick
        // now. The re-activation guard (st.completed) keeps this final value
        // frozen on subsequent ticks.
        const double boundaryNow = st.cycleBase + endOfCurrentCycle;
        const double elapsed = boundaryNow - st.timeBase;
        emit<SFTime>(ctx, node, "elapsedTime", static_cast<SFTime>(elapsed));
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
    const std::int64_t cycleIndex = cycleIndexAt(cycleSinceStart, gCycle);
    if (cycleIndex != st.lastCycleAnnounced) {
      // The cycles before this one are complete (X3D 4.1 cycleComplete).
      if (cycleIndex > st.lastCycleAnnounced)
        emitCycleComplete(node, st.cycleBase + cycleIndex * gCycle, cycleIndex, ctx);
      st.lastCycleAnnounced = cycleIndex;
      // cycleTime is the current cycle's start, not the tick's `now`.
      emitCycleTime(node, st.cycleBase + cycleIndex * gCycle, ctx);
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
    emit<SFTime>(ctx, node, "elapsedTime", static_cast<SFTime>(elapsed));
    emitCycleOutputs(node, frac, now, elapsed, ctx);
    st.lastCycleTick = now;
  }

  void activate(x3d::nodes::X3DTimeDependentNode *node, State &st, double startTime,
                double now, double cycle, X3DExecutionContext &ctx) {
    st.active = true;
    st.paused = false;
    st.timeBase = startTime;
    st.cycleBase = startTime;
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

  void deactivate(x3d::nodes::X3DTimeDependentNode *node, State &st,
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

  static bool pauseDue(const x3d::nodes::X3DTimeDependentNode *node, double now) {
    const double pauseTime = node->getPauseTime();
    return pauseTime > node->getResumeTime() && pauseTime <= now;
  }

  void handlePauseResume(x3d::nodes::X3DTimeDependentNode *node, State &st, double now,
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

  // cycleInterval with the spec divide-by-zero guard (treat <= 0 as 1 for the
  // fraction math; a non-looping sensor with cycle <= 0 deactivates after one
  // tick because sinceStart >= cycle is immediately true).
  static double guardCycle(double cycle) { return cycle > 0.0 ? cycle : 1.0; }

  // The whole cycles in `since`, kept within what a double counts exactly: a
  // tiny cycleInterval must not overflow the index (or wrap cycleTime).
  static std::int64_t cycleIndexAt(double since, double cycle) {
    constexpr double kMaxIndex = 9007199254740992.0; // 2^53
    const double q = std::floor(since / cycle);
    if (!(q > 0.0)) return 0;
    return static_cast<std::int64_t>(std::min(q, kMaxIndex));
  }

  // fraction in [0,1]: looped → wrap (boundary maps to 1.0 momentarily handled
  // by the single-shot/cycle-boundary paths above); non-looped → clamp.
  static double fractionAt(double sinceStart, double cycle, bool loop) {
    const double c = guardCycle(cycle);
    double f = sinceStart / c;
    if (loop) {
      f = f - std::floor(f); // wrap into [0,1)
    } else if (f < 0.0) {
      f = 0.0;
    } else if (f > 1.0) {
      f = 1.0;
    }
    return f;
  }

  // Spec 8.4.1 fraction_changed: f = fractionalPart((now-startTime)/cycle);
  //   if (f == 0.0 && now > startTime) fraction_changed = 1.0 else f.
  // `sinceStart` is the sensor's own time since startTime, without paused
  // spans (§8.2.4.4), so a clock frozen at startTime still reads 0.
  // `gCycle` must already be the divide-by-zero-guarded cycle. This applies the
  // boundary rule on the looping continuous path too: a tick that lands
  // exactly on a cycle boundary (sinceStart a positive multiple of the cycle)
  // emits 1.0 rather than the wrapped 0.0.
  static double fractionWithBoundary(double sinceStart, double gCycle, bool loop) {
    const double f = fractionAt(sinceStart, gCycle, loop);
    if (f == 0.0 && sinceStart > 0.0) {
      return 1.0;
    }
    return f;
  }

  std::unordered_map<x3d::nodes::X3DTimeDependentNode *, State> state_;
  std::unordered_set<const X3DExecutionContext *> filteredContexts_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TIME_DEPENDENT_SYSTEM_HPP
