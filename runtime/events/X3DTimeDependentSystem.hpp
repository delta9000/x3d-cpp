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
// onto the node's outputOnly fields through the cascade). All writes queue
// physical events so downstream ROUTEs fire in the same timestamp.
#ifndef X3D_RUNTIME_TIME_DEPENDENT_SYSTEM_HPP
#define X3D_RUNTIME_TIME_DEPENDENT_SYSTEM_HPP

#include "OrderedNodeMap.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <cstdint>
#include <string>
#include <unordered_set>

namespace x3d::nodes { class X3DTimeDependentNode; }

namespace x3d::runtime {

struct FieldAddress;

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
  X3DTimeDependentSystem();
  ~X3DTimeDependentSystem() override;

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;

  // An active node that leaves the scene reports isActive FALSE (and isPaused
  // FALSE when paused) in the removal timestamp.
  void beforeDetach(X3DNode *node, X3DExecutionContext &ctx) override;

  void detach(X3DNode *node, X3DExecutionContext &) override;
  void update(double now, X3DExecutionContext &ctx) override;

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
    double cycleBase = 0.0; // the start of cycle `baseCycle`
    std::int64_t baseCycle = 0;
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
    // The node has been active since it was read.
    bool activatedOnce = false;
    // activate() moved startTime, and that event is still to be delivered.
    bool startTimePosted = false;
    // The tick whose continuous outputs were last sent. A tick re-runs update()
    // until its cascade settles (§4.4.8.3); the outputs go out once per tick.
    std::uint64_t outputsTick = ~std::uint64_t{0};
  };

  // timing reads (overridable for nodes that spell these differently)
  virtual bool readEnabled(x3d::nodes::X3DTimeDependentNode *node) const;
  virtual bool readLoop(x3d::nodes::X3DTimeDependentNode *node) const;
  virtual double readCycleInterval(x3d::nodes::X3DTimeDependentNode *node) const;
  // The cycle interval is not known yet, as of a sound that is still loading.
  virtual bool awaitsCycleInterval(x3d::nodes::X3DTimeDependentNode *) const { return false; }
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
                                X3DExecutionContext &ctx);

  // Sample the pause edge without emitting the continuous ROUTE outputs.
  virtual void samplePause(x3d::nodes::X3DTimeDependentNode *, double, double);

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
                             X3DExecutionContext &ctx);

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
                                 std::int64_t completed, X3DExecutionContext &ctx);

  // Post an outputOnly via the cascade (writes the node field + fans out).
  template <typename T>
  static void emit(X3DExecutionContext &ctx, X3DNode *node,
                   const std::string &field, T value) {
    ctx.postPhysicalEvent(node, field, std::any(value));
  }

private:
  bool acceptTimingInput(const FieldAddress &addr, const std::any &value,
                         double now);

  void advance(x3d::nodes::X3DTimeDependentNode *node, State &st, double now,
               X3DExecutionContext &ctx);

  void activate(x3d::nodes::X3DTimeDependentNode *node, State &st, double startTime,
                double now, double cycle, X3DExecutionContext &ctx);

  void deactivate(x3d::nodes::X3DTimeDependentNode *node, State &st,
                  X3DExecutionContext &ctx);

  static bool pauseDue(const x3d::nodes::X3DTimeDependentNode *node, double now);

  void handlePauseResume(x3d::nodes::X3DTimeDependentNode *node, State &st, double now,
                         X3DExecutionContext &ctx);

  // cycleInterval with the spec divide-by-zero guard (treat <= 0 as 1 for the
  // fraction math; a non-looping sensor with cycle <= 0 deactivates after one
  // tick because sinceStart >= cycle is immediately true).
  static double guardCycle(double cycle);

  // The whole cycles in `since`, kept within what a double counts exactly: a
  // tiny cycleInterval must not overflow the index (or wrap cycleTime).
  static std::int64_t cycleIndexAt(double since, double cycle);

  // fraction in [0,1]: looped → wrap (boundary maps to 1.0 momentarily handled
  // by the single-shot/cycle-boundary paths above); non-looped → clamp.
  static double fractionAt(double sinceStart, double cycle, bool loop);

  // Spec 8.4.1 fraction_changed: f = fractionalPart((now-startTime)/cycle);
  //   if (f == 0.0 && now > startTime) fraction_changed = 1.0 else f.
  // `sinceStart` is the sensor's own time since startTime, without paused
  // spans (§8.2.4.4), so a clock frozen at startTime still reads 0.
  // `gCycle` must already be the divide-by-zero-guarded cycle. This applies the
  // boundary rule on the looping continuous path too: a tick that lands
  // exactly on a cycle boundary (sinceStart a positive multiple of the cycle)
  // emits 1.0 rather than the wrapped 0.0.
  static double fractionWithBoundary(double sinceStart, double gCycle, bool loop);

  OrderedNodeMap<x3d::nodes::X3DTimeDependentNode, State> state_;
  std::unordered_set<const X3DExecutionContext *> filteredContexts_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TIME_DEPENDENT_SYSTEM_HPP
