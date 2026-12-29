---
title: Followers
summary: §39 Followers component runtime — Damper (IIR cascade) and Chaser (FIR tap sum) smoothing of field values, all 14 node types.
tags: [subsystem, followers, damper, chaser, animation]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - system-interpolators.md
  - event-cascade.md
---

# Followers

## Purpose

The Followers System animates scene-graph field values by *smoothing* a stream of `set_destination` events toward their target, rather than sampling a keyframe table the way the [interpolators](system-interpolators.md) do. It covers all fourteen nodes of ISO/IEC 19775-1 §39 (Followers component) — seven value types, each as a Damper (a critically-shaped IIR low-pass) and a Chaser (a fixed-duration FIR tap sum).

## Behavior

- A follower has no `key`/`keyValue`; it holds an output and chases a moving
  `set_destination`, emitting `value_changed` each tick while in transition
  and toggling `isActive` at the transition boundaries.

This subsystem mirrors the shape of the Interpolator System: a small arithmetic layer (`FollowerArith`) plus two generic `System`-derived templates wired into node handlers at scene-construction time by an `attachFollowers` scene-walk.

## Key files

| File | Role |
|---|---|
| `runtime/events/FollowerArith.hpp` | Per-type arithmetic the two systems are generic over: `FollowerArith<T>::lerp` / `dist` / `reshapeLike` for `float`, `SFVec2f`, `SFVec3f`, `SFColor`, and `SFRotation` (rotation `lerp` is `slerpRotation`; `dist` is the geodesic angle via `atan2` on the relative quaternion, short-circuiting equal values). `MFFollowerArith<Elem>` provides element-wise `lerp`/`dist` and the length-reconciling `reshapeLike` for the `MFVec3f`/`MFVec2f` (Coordinate/TexCoord) types. `FollowerState<T>` is the same for a damper's filters, held in double: `widen`, `step`, `settled`, `narrow`. |
| `runtime/events/FollowerSystem.hpp`, `runtime/events/FollowerSystem.cpp` | Two generic `System` templates: `DamperSystem<NodeT,ValueT>` (§39.3.2 IIR damper cascade) and `ChaserSystem<NodeT,ValueT>` (§39.3.1 FIR tap sum). The implementation file defines the response functions and instantiates the 14 registered node types. Each system installs `set_destination` / `set_value` handlers on attach. Both compute their output in `endTick(now, ctx)`, once per timestamp after the timestamp's inputs, and latch per-tick state in `beginTick(now, ctx)`. |
| `runtime/events/FollowerRegistration.hpp` | `makeFollowerSystems()` — the single source of truth for the 14-system list (7 types × Damper + Chaser). `attachFollowers(scene, ctx)` (declared in `runtime/events/X3DSceneBridge.hpp`, defined in `X3DSceneBridge.cpp`) is the production caller that walks the scene once, keeps the `X3DFollowerNode` nodes, and offers each of them to every system's `attach` in scene order. |

## Interfaces and seams

### Exposed interface

The public entry point for embedders is `attachFollowers`, declared in `runtime/events/X3DSceneBridge.hpp` and called right after `attachInterpolators` in the production tick setup (`tools/x3d-cli/sim_runtime.hpp`):

```cpp
// Call after ctx.buildSceneGraph(scene) to wire all followers.
void attachFollowers(Scene &scene, X3DExecutionContext &ctx);
```

Both systems are subclasses of `System` from `runtime/events/X3DSystem.hpp` (the same base the Interpolator/EventUtility systems use). The 14 instances built by `makeFollowerSystems()`:

```cpp
// runtime/events/FollowerRegistration.hpp
DamperSystem<ScalarDamper, float>          ChaserSystem<ScalarChaser, float>
DamperSystem<PositionDamper, SFVec3f>      ChaserSystem<PositionChaser, SFVec3f>
DamperSystem<PositionDamper2D, SFVec2f>    ChaserSystem<PositionChaser2D, SFVec2f>
DamperSystem<ColorDamper, SFColor>         ChaserSystem<ColorChaser, SFColor>
DamperSystem<OrientationDamper, SFRotation> ChaserSystem<OrientationChaser, SFRotation>
DamperSystem<CoordinateDamper, MFVec3f>    ChaserSystem<CoordinateChaser, MFVec3f>
DamperSystem<TexCoordDamper2D, MFVec2f>    ChaserSystem<TexCoordChaser2D, MFVec2f>
```

### Seam points

- `set_destination` / `set_value` handler registration — `attach(node, ctx)` installs `setOnSet_destinationHandler` and `setOnSet_valueHandler` lambdas (matched by `dynamic_cast<NodeT*>`, so the scene-walk is safe to offer every node). `set_destination` updates the target and activates the transition; `set_value` snaps the output, keeps the destination and starts a new transition from the received value towards it (§39.3.3). A `set_value` that stops a running transition sends `isActive` FALSE in that timestamp and TRUE on the next tick; one that arrives while idle sends TRUE at once; one equal to the destination starts nothing.
- Dual write on output — each emission both calls the node's own `emitValue_changed` / `emitIsActive` setter and `ctx.postEvent(node, "value_changed"|"isActive", …)` to seed the [Event cascade](event-cascade.md), so downstream ROUTEs fire. This matches the Interpolator System's `postEvent` path.
- `attachFollowers` scene-walk — mirrors `attachInterpolators`; `makeFollowerSystems()` is the registry, `attachFollowers` in `X3DSceneBridge.cpp` is the production wiring.

### Spec-conformance annotations

- Damper (§39.3.2) — `DamperSystem` models a cascade of `order` (clamped to the field range [0,5]) first-order IIR lerp-filters, each driven with `α = exp(-dt/τ)`. `order==0` or `τ<=0` forwards a received destination to `value_changed` in the handler, in the same timestamp; a transition that was running ends with `isActive=false`. Convergence is tested before the step (the end-of-transition snap replaces the next filter step) against the per-filter `tolerance`, inclusive (a negative `tolerance` uses the `0.001` default per the spec), or when no float output can show the difference any more, so `tolerance` 0 and values of any size end. The filters are doubles: a frame's step near the destination can be smaller than a float step of the value.
- Damper timing — one step per timestamp, in `System::endTick`, after the timestamp's inputs, so the step does not depend on whether an input came in the host's batch, a ROUTE or a Script.

    | Received in a timestamp | Effect |
    |---|---|
    | A destination | Applies from the next step. The step chases the destination held at the end of the previous timestamp, which `beginTick` latches (§39.2: the output follows events received at earlier times). An end test that passes in that timestamp snaps to the old destination and keeps going |
    | A destination that starts a transition | Sends only `isActive=TRUE`. The filters rest at the old destination, and the first step is the next tick |
    | `tau`, `tolerance` | Apply to its step |
    | `set_value` | Resets all filter states to the received value and replaces the step, so its value is the one `value_changed` event ROUTEs receive |

- Chaser (§39.3.1) — each `set_destination` adds a timestamped delta tap from the previously received destination to the new one. Tap progress uses `R(x) = (1 − cos(πx))/2`. During the duration window, weighted taps are summed onto the latest settled baseline; expired taps advance that baseline. `SFRotation` taps compose quaternion deltas using SLERP.
- Chaser `set_value` — clears all taps and adds one from the received value to the destination; the received value is its timestamp's output.
- Chaser time — every event of a timestamp, whether from the host's batch, a ROUTE or a Script, takes that timestamp's time as its `T_n`; there are no time slots.
- Chaser limits — at most 1024 taps overlap, and the taps together hold at most 2^22 value elements (an MF tap counts its length). Past either cap the oldest tap completes early, so a long `duration` under a fast destination stream costs bounded work and memory per tick.
- Initial transition — an unsettled follower publishes `isActive=TRUE` before animating. A damper whose initial values already meet the convergence criterion, or whose order or tau makes it a passthrough, starts settled and publishes the destination once. All seven damper types use a browser-selected cutoff of 0.001 in their corresponding distance metric for negative `tolerance`. A transition queued before the first `update` starts at that update's time, whatever the host's clock origin, negative clocks included. The same holds for a destination or value a damper receives before the first tick.
- MF length reconciliation (FOL overlap fix) — for the `MFVec3f`/`MFVec2f` (Coordinate/TexCoord) followers, `reshapeLike` broadcasts a length-1 seed up to the destination's length so the damper cascade / chaser FIR taps can converge element-wise rather than stalling on a length mismatch. A chaser extends its output the same way before each tap, so points that a longer destination adds start at the last point of the old value.
- FOL-5 — overlapping destination events accumulate as independent FIR taps using the §39.3.1 response, including quaternion delta composition for `SFRotation`.

## Related

- [Interpolators](system-interpolators.md)
- [Event Cascade subsystem](event-cascade.md)
- [Architecture](../../explanation/architecture.md)
