---
title: Time
summary: TimeSensor system and the time-dependent node base that drives all time-indexed behaviors.
tags: [subsystem, time, timesensor, time-dependent]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - execution-context.md
  - system-interpolators.md
  - routes.md
  - sensors.md
---

# Time

## Purpose

The Time System advances time-dependent nodes one tick at a time and emits their spec-mandated output events into the cascade. It owns the X3D clock state machine for every node that carries `startTime`/`stopTime`/`pauseTime`/`resumeTime` fields (`X3DTimeDependentNode`), driving the full lifecycle: idle → active → (paused) → deactivated. For the `TimeSensor` node specifically it also computes and posts `fraction_changed`, `time`, `cycleTime`, and `elapsedTime` on every relevant tick edge, and the X3D 4.1 `cycleComplete`, `cycleCompleteTime` and `cycleCount` outputs.

## Key files

| File | Role |
|---|---|
| `runtime/events/X3DTimeDependentSystem.hpp`, `runtime/events/X3DTimeDependentSystem.cpp` | Base `System` implementing the full X3D clock state machine (activation/pause/deactivation/elapsed-time) shared by every time-dependent node. Per-node state is held in the system, not on the node. |
| `runtime/events/TimeSensorSystem.hpp` | Concrete `X3DTimeDependentSystem` for `TimeSensor`. Guards `attach` to `TimeSensor*`, reads `enabled`/`loop`/`cycleInterval`, and implements `emitCycleOutputs` (→ `fraction_changed`, `time`), `emitCycleTime` (→ `cycleTime`) and `emitCycleComplete` (→ `cycleComplete`, `cycleCompleteTime`, `cycleCount`). |
| `runtime/events/X3DSystem.hpp` | `System` base class — defines `attach(node, ctx)` and the default no-op `update(now, ctx)`. `X3DTimeDependentSystem` inherits from `System`. |
| `runtime/events/tests/timesensor_test.cpp` | Lifecycle edge-case test suite (doctest case `timesensor_test` in the `x3d_events_tests` target). |
| `runtime/events/tests/timesensor_rtc_test.cpp` | Regression suite for TimeSensor clock and input edge cases in `x3d_events_tests`. |
| `runtime/events/tests/animation_test.cpp` | End-to-end animation chain test using `TimeSensorSystem` (doctest case `animation_test` in the `x3d_events_tests` target). |

## Interfaces and seams

### Exposed interface

`TimeSensorSystem` is a `System` subclass. A browser (or test harness) registers it once with the execution context and calls `attach` for every `TimeSensor` node:

```cpp
// Register the system (once per context)
auto sys = std::make_shared<x3d::runtime::TimeSensorSystem>();
ctx.addSystem(sys);

// Enroll each TimeSensor in the scene
sys->attach(timeSensorNode, ctx);

// Each tick the context calls update internally:
// sys->update(now, ctx);  // called by X3DExecutionContext::tick(now)
```

`X3DExecutionContext::tick(now)` calls `update(now, ctx)` on every registered system before draining the event cascade. The system posts all output events via `ctx.postEvent(node, "<fieldName>", value)`, so downstream ROUTEs fire in the same timestamp quantum (see [Event cascade](event-cascade.md) and [ROUTEs](routes.md)).

### Per-node state

`X3DTimeDependentSystem` holds per-node lifecycle state in a private `OrderedNodeMap<X3DTimeDependentNode, State>` (`runtime/events/OrderedNodeMap.hpp`), which `update` visits in attachment order. The `State` struct tracks:

| Field | Meaning |
|---|---|
| `active` | Whether the node is currently active. |
| `paused` | Whether the node is paused (outputs frozen). |
| `timeBase` | Effective activation origin, shifted forward by any paused spans so that `elapsed = now - timeBase` excludes paused intervals. |
| `cycleBase` / `baseCycle` / `cycleInterval` / `lastCycleTick` | Start and index of the cycle that phase is counted from, and last evaluated tick. Changing `cycleInterval` rebases on the current cycle without changing elapsed time or the cycle count, so the clock keeps its resolution after any number of cycles; an interval shorter than the elapsed cycle completes that cycle. |
| `pausedAt` | Tick when pausing took effect; the resume shift excludes the entire observed paused span. |
| `pausedCycle` / `pausedCycleStart` | Cycle reached at the pause tick and its original start time. When the pause crosses a loop boundary, the clock reports it on resume with the time it happened. Changing the interval preserves that time. Turning off looping during the pause lets the sensor finish the cycle it reached. |
| `activeStartTime` | `startTime` snapshotted at activation; the lifecycle uses this frozen value while active (spec §8.2.4.3 requires `set_startTime` to be ignored mid-run). |
| `completed` / `completedStartTime` | Re-activation guard: a finished single-shot must not auto-restart unless a new `startTime` is set. |
| `fresh` | No enabled evaluation has seen the node yet: it was just read or added, or it is disabled. Decides the read rule below. |
| `lastCycleAnnounced` | Index of the last cycle whose `cycleTime` pulse was emitted; ensures exactly one pulse per boundary. |
| `lastCycleAnnounced` (fraction) | Once a later cycle has begun, a node that got `loop` FALSE wraps its fraction like a looping one until the cycle ends, so `fraction_changed` stays the cycle fraction (§8.4.1). |
| `outputsTick` | `tickGeneration()` of the last continuous outputs (`elapsedTime` and `emitCycleOutputs`). A tick re-runs `update` until its cascade settles; the outputs go out once per tick, so observers and ROUTEs see one `fraction_changed` per tick. |

### Reads, enables and ends

| Case | Behaviour | Clause |
|---|---|---|
| A non-looping node whose one cycle ended before its first enabled evaluation | Sends no events and counts as completed for that `startTime`. Applies to a node read from a file, added later, or enabled at run time, and to a media node whose duration is known by then | §8.2.4.3 |
| A `stopTime` after `startTime` that passed before the node was read | The node stays inactive and sends no events | §8.2.4.3 |
| Enabling a node | Activity is decided from the fields as they are then; an earlier completed run does not block it | §8.4.1 |
| A non-looping cycle end and a `stopTime` both passed since the last tick | The node ends at the earlier of the two, with the final `time` and `elapsedTime` of that instant | §8.4.1 |
| A tick reaches the end of a non-looping cycle and a pause is due | The cycle completes at its boundary. A pause that already took effect on an earlier tick shifts the boundary by the time spent paused | §8.2.4.3, §8.2.4.4 |
| A scheduled stop at a cycle boundary | The cycle counts as complete, including when the tick overshoots the stop. A looping sensor reports the latest cycle completed through `stopTime` | 4.1 §8.4.1 |
| A tick exactly at `cycleBase + N × cycleInterval` for positive N | The cycle count advances and the fraction reaches 1 even if dividing elapsed time by the interval rounds above or below N. The next representable tick is already in the next cycle | §8.4.1 |
| A stop or disable once a later cycle has begun | The final `fraction_changed` is the cycle fraction, whatever `loop` is then | §8.4.1 |
| A node paused with its clock at `startTime` | On resume `fraction_changed` is 0: the end-of-cycle 1 applies only once the node's own time, without paused spans, has passed `startTime` | §8.2.4.4, §8.4.1 |
| A looping node whose `startTime` has passed when it first runs, in a file that declares X3D 4.1 or later | `startTime` is sent with the activation time, so the first cycle begins then. Earlier or undeclared versions keep the authored `startTime`; so does a start that comes due while the node waits | 4.1 §8.2.4 |
| `TimeSensor.reverse` TRUE (X3D 4.1) | `fraction_changed` is 1 minus the fraction in the rows above, so a reversed run ends at 0 | 4.1 §8.4.1 |

State lives in the system, never on the node — the node and its reflection `FieldTable` remain the source of truth; outputs flow back onto the node's `outputOnly` fields through the cascade.

### Seam points

- `X3DExecutionContext::addSystem` / `tick` — The execution context drives the system on every tick. See [Execution context](execution-context.md).
- `emitCycleOutputs` (virtual hook) — Derived systems override this to emit their node-specific continuous outputs each active, unpaused tick. `TimeSensorSystem` emits `time` and `fraction_changed` here.
- `emitCycleTime` (virtual hook) — Derived systems override this to emit a cycle-start pulse. `TimeSensorSystem` emits `cycleTime` here.
- `emitCycleComplete` (virtual hook) — called with a NaN end time and count 0 at each run start (activation or restart in place), and at the end of each completed cycle with the cycle's end time and the number of cycles completed in the run. Several boundaries crossed in one tick produce one call with the latest values. A partial cycle contributes nothing. The cycle index is capped at 2^53 and `cycleCount` saturates at the SFInt32 maximum. `TimeSensorSystem` sends `cycleCount` on every call and `cycleComplete` TRUE plus `cycleCompleteTime` at a cycle end.
- `readEnabled` / `readLoop` / `readCycleInterval` (virtual reads) — Overridable per node type. `MediaTimeSystem` (`runtime/events/MediaTimeSystem.hpp`, attached by `attachStandardRuntime`) uses them for `AudioClip` and `MovieTexture`: `enabled`, `loop`, and a cycle of one media pass, `duration_changed` divided by the pitch or speed captured at activation. Active `set_pitch` and `set_speed` deliveries are ignored.
- Unknown durations — A duration of -1, before load, plays until `stopTime`. A non-looping node with a `startTime` before `SessionOptions::startTime` stays inactive until its duration is known, since the run may have ended before the session began. A consumer that opens a movie calls `reportMovieDuration(ctx, movie, seconds)` once its duration is known; this posts `duration_changed` through the event cascade and supplies the lifecycle clock.
- Removal — `beforeDetach`: an active node that leaves the scene sends `isActive` FALSE (and `isPaused` FALSE when paused) in the removal's timestamp.
- Timing input filter — The shared base registers a filter with each execution context it is attached to (once per context). It rejects active `startTime` and `stopTime <= startTime` input events before the cascade writes or routes them (§8.2.4.3). This covers TimeSensor, AudioClip, MovieTexture, and SoundTimeSystem's v4 sound nodes; ordered stop-then-start restart remains accepted. `MediaTimeSystem` adds its own filter on the same hook for active `set_pitch` / `set_speed`.
- `ctx.postEvent` — All output writes go through `X3DExecutionContext::postEvent`; the cascade fans them out to connected ROUTEs in the same tick. See [ROUTEs](routes.md).
- Interpolator downstream — `fraction_changed` from `TimeSensorSystem` is the canonical clock signal that drives interpolators. See [Interpolators](system-interpolators.md).
- Sensor layer — `TimeSensorSystem` is one of the sensor-like systems registered through the `System` pattern. See [Sensors overview](sensors.md).

## Time origin (absolute epoch vs. application-relative)

X3D's `SFTime` is normatively defined as seconds since the Unix epoch (00:00:00
GMT, 1 Jan 1970), so a strict reading makes `startTime=0` mean *1970* and treats a
`loop=TRUE` `TimeSensor` as having run since the epoch. Castle Game Engine documents
why that is awkward in practice — huge time values lose precision in shaders, you
cannot pause, and `startTime=0` is not "now" — and adds a `NavigationInfo.timeOriginAtLoad`
extension so `startTime=0` means *application load*
(see [the Castle write-up](https://castle-engine.io/x3d_time_origin_considered_uncomfortable)).

This SDK does not bake a time origin in. `TimeSensorSystem` (and every other
time-dependent system) reads time only via the `now` value the embedder passes to
`X3DExecutionContext::tick(now)` — it never calls a wall clock itself. The *consumer*
chooses the origin:

- Application-relative (the native example renderers). Both
  feed `now` starting at ≈0 at load — the OpenGL PoC feeds `glfwGetTime()`, the CPU
  rasterizer's `--animate` feeds `frame / fps`. With this feeding, `startTime=0`
  behaves as *at load* — i.e., x3d-cpp gets Castle's `timeOriginAtLoad` behaviour for
  free, which is why authored loop animations begin immediately and stay in
  float-friendly ranges. Pausing/scrubbing is just "stop advancing / rewind `now`".
- Absolute epoch (strict conformance). A consumer that needs literal spec
  semantics — e.g. a file authoring an absolute `startTime` as a real wall-clock
  instant — feeds Unix-epoch `now`. The SDK honours whatever it is given.
  The desktop browser and the web viewer do this, as other X3D browsers do: a
  one-shot `TimeSensor` with the default `startTime` ended in 1970 and waits for
  its click, and Scripts read today's date.

`SessionOptions::startTime` (`x3d_session_options.start_time`) is `now` until the
first tick, so a Script's `initialize()` reads the same clock.

A looping node in a file that declares X3D 4.1 starts its first cycle on
activation under either origin.

Strict-conformance nuance: because the origin is the consumer's choice, a file
that authors an absolute `startTime` will *phase differently* under application-relative
feeding than under epoch feeding. For loop animations with `startTime <= now` this only
shifts the phase, not whether they animate; it matters only for content keyed to an
absolute instant. This is a deliberate contract, not a bug — see finding `TIME-ORIGIN-1`.

## Related

- [Architecture](../../explanation/architecture.md)
