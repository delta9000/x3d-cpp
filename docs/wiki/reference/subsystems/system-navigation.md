---
title: Navigation
summary: The navigation types, zoom, pan, viewAll and reset, avatar collision, terrain following and head pose.
tags: [subsystem, navigation, examine, explore, fly, walk, lookat, collision, head-pose, viewall]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - system-viewpointbind.md
  - system-pointing.md
  - execution-context.md
  - ../runtime-session.md
---

# Navigation

## Purpose

The Navigation System drives the bound Viewpoint from the consumer-supplied input seam each tick. It reads the `PointerState` drag deltas and `KeyState` held keys together with the bound `NavigationInfo` and mutates the bound Viewpoint's *user offset* — never the authored `position`/`orientation` fields (ISO/IEC 19775-1:2023 §23.2.3).

## Behavior

- It implements EXAMINE orbiting, EXPLORE, FLY translation, WALK with terrain
  following and gravity, LOOKAT framing, and NONE.
- FLY and WALK use collision checks; EXAMINE, EXPLORE and LOOKAT do not.
- Besides the pointer drag and the arrow keys, the host can send zoom, pan and
  analog move and look gestures, frame the whole scene (`viewAll`) and return to the
  bound viewpoint (`resetView`). See [Gestures](#gestures-viewall-and-reset).

The system also provides the `HeadPose` seam through which a CAVE consumer can inject a per-wall head-tracking pose that is composed onto the effective view after the navigation offset.

The parse-time range diagnostic walk also checks orthographic `fieldOfView` values as a four-value extent tuple. `OrthoViewpoint` retains its ClassicVRML-compatible `MFFloat` storage; `range_detail::orthoFieldOfView4()` provides a fixed `SFVec4f` view for valid tuples.

Interactive Anchor dispatch consults URL candidates in authored order. The SDK
can change worlds when it finds a compatible X3D document. Anchor destinations
handled by the embedding application reach its Anchor callback.

## Key files

| File | Role |
|---|---|
| `runtime/events/NavigationSystem.hpp`, `runtime/events/NavigationSystem.cpp` | The `System` subclass — the mode implementations, gestures, viewAll framing, collision + terrain following, Collision-node events, cross-tick state, vector helpers, LOOKAT transition state machine |
| `runtime/events/NavigationMode.hpp` | `NavigationMode`, the `kModifier*` pointer bits and `resolveNavigationMode`, shared with the pointer systems |
| `runtime/scene/PickSystem.cpp` | `castCollidable` — the collision query (Collision gating, proxy, Switch/LOD selection), reusing the pick narrow phase |
| `runtime/scene/CollisionIndex.hpp`, `runtime/scene/CollisionIndex.cpp` | World boxes of the collidable placements |
| `runtime/events/HeadPose.hpp` | Pure-data struct: `position`, `orientation`, `revision`; set by the consumer for head-tracking |
| `runtime/events/ViewpointOffset.hpp` | Per-viewpoint user offset (`Mat4 local`); navigation accumulates into this rather than the authored fields |
| `runtime/events/tests/navigation_test.cpp` | Unit test (doctest case `navigation_test` in the `x3d_events_tests` target) covering the modes |
| `runtime/events/tests/navigation_gestures_test.cpp` | Zoom, pan and move gestures per mode, viewAll (field and request, OrthoViewpoint), reset, EXPLORE modifiers and Shift-click over a TouchSensor |
| `runtime/extract/tests/navigation_view_session_test.cpp` | Sessions: views at the poles, moving viewpoints, layer switches, OrthoViewpoint, avatar clearance far from the origin |
| `runtime/events/tests/collision_test.cpp` | Unit test (doctest case `collision_test`): FLY/WALK collision, Collision events, enabled gating, proxy, step height, line geometry |

Camera rotations use the shared `rotationFromMatrix` in `Mat4.hpp` and `quatMul`
in `Interpolation.hpp`. Pointer state is polled each tick without revision
tracking; drag deltas depend on the current and previous screen positions.

## Interfaces and seams

### Exposed interface

Set `SessionOptions::interaction.navigation` to install SDK navigation and get
its handle from `session->navigation()`. Low-level hosts can select navigation
through `attachInteraction`. With that wiring, navigation reads the pointer
after pointing sensors and Anchors have had their chance to claim it, and the
three run ahead of the view-dependent systems (LOD, Billboard, the
environmental sensors), so a move is seen in the tick it happens. Hosts
that own navigation can omit this system and still select either pointer
system. See [SessionOptions](../runtime-session.md#behavior-and-input).

The host maps native keys to these navigation codes via `ctx.keys().setKey`:

```cpp
static constexpr int NavigationSystem::kKeyForward = 1; // UP arrow / W
static constexpr int NavigationSystem::kKeyBack    = 2; // DOWN arrow / S
static constexpr int NavigationSystem::kKeyLeft    = 3; // LEFT arrow / A
static constexpr int NavigationSystem::kKeyRight   = 4; // RIGHT arrow / D
```

The arrow keys travel in FLY and WALK, zoom (forward/back) and orbit
(left/right) in EXAMINE and EXPLORE, and do nothing in LOOKAT and NONE.

Gesture calls accumulate until the next `update`. When the active layer has an empty viewpoint stack, navigation uses that layer's private default camera. Its navigation pose is kept per layer, and a continuous bind preserves the eye when switching between the default camera and an authored viewpoint. The default camera contributes no nodes to the viewpoint list. The default camera in a LayoutLayer is orthographic.

| Call | EXAMINE, EXPLORE, LOOKAT | FLY | WALK |
|---|---|---|---|
| `zoom(amount)` | Distance to the point of rotation shrinks by `exp(-amount)`; a zoom-out past float range leaves the eye in place | `amount × 10` seconds of forward travel at `speed` | Same as FLY, on the ground |
| `pan(dx, dy)` | Eye and pivot slide across the view, grabbing the world (normalized screen units) | Strafe and rise | Strafe and move forward |
| `setMove(f, r, u)` | Forward zooms, right/up orbit (held until changed) | Travel in three axes, clamped with the keys | Horizontal travel; `u` ignored |
| `setLook(right, up)` | Orbit the eye right and up, 2 radians per second at 1 (held until changed); nothing in LOOKAT | Turn the view right and up at the same rate | Same as FLY |
| `lookDelta(right, up)` | Nothing | Turn the view by radians, once. Calls add up to at most a full turn per axis | Same as FLY |
| `viewAll()` | Frame the scene (below) | Same | Same |
| `viewObject()` | Go to the object under the pointer as a LOOKAT click does, or `viewAll` where there is none | Same | Same |
| `levelView()` | Turn to the horizon, without pitch or roll. The eye and the heading stay | Same | Same |
| `setSpeedScale(s)` | Times `NavigationInfo.speed`, or a GeoViewpoint's own speed, for zoom and pan | The same, for travel | Same as FLY |
| `setCollision(false)` | Collision nodes report no contact | The same, and geometry does not stop the avatar | Same as FLY, and the avatar stands on the ground |
| `setOrbitScene(true)` | Where `centerOfRotation` is 0 0 0, turn and zoom about the centre of the visible scene's bounds (below). Off by default | Nothing | Nothing |
| `resetView()` | Clear the user offset, pan pivot and LOOKAT transition | Same, plus the held fly orientation | Same |
| `setViewOffset(m)` | Replace the user offset (the bound viewpoint's local `ViewpointOffset`) on the next update and end any LOOKAT transition; `viewOffset()` reads it as of the last update | Same | Same |

#### A held scene

A host pauses a scene by ticking at an unchanged time. Drags, `zoom` and `pan` need no
time and work then. What takes time follows the scene's time plus the seconds the
host passes to `X3DExecutionContext::advanceViewer(seconds)` before the tick:

| Takes time | Without `advanceViewer` in a held scene |
|---|---|
| Held keys, `setMove`, `setLook` | Do nothing |
| WALK's fall | Hangs in the air |
| LOOKAT and `viewObject()` transitions | Stay at their start, and drags do nothing until they end |
| Viewpoint transitions (§23.3.1) | The view stays at the old viewpoint |

`now()`, TimeSensors and the timestamps of events, `transitionComplete` and
`collideTime` included, stay the scene's.

`setForcedMode(mode)` overrides `NavigationInfo.type` until reset with
`std::nullopt`; `activeMode()` reports the mode the last update used.

`HeadPose` is a plain struct the consumer fills and hands to the execution context:

```cpp
struct HeadPose {
    SFVec3f    position{0, 0, 0};
    SFRotation orientation{0, 0, 1, 0};
    unsigned long revision = 0;
    void set(const SFVec3f &pos, const SFRotation &ori); // bumps revision
};
```

### Seam points

- `X3DExecutionContext::boundViewpoint()` — returns the currently bound `X3DViewpointNode`-derived node (Viewpoint / OrthoViewpoint / GeoViewpoint). Navigation reads its `position`, `orientation`, `centerOfRotation`, and `fieldOfView` via reflection; GeoViewpoint positions and centers are converted through GeoNodes and its orientation uses the tangent frame, and writes the effective pose back through `ctx.setViewpointOffset`. It never casts to a concrete type.

- `X3DExecutionContext::boundNavigationInfo()` — returns the bound `NavigationInfo`. Navigation reads `getType()` to resolve the active mode (first recognized value wins, §23.4.4), `getSpeed()` for FLY translation scaling, and `getTransitionTime()`/`getTransitionType()` for LOOKAT animation. It calls `ctx.postEvent(nav, "transitionComplete", …)` at the end of a LOOKAT transition.

- `X3DExecutionContext::pointerState()` — `PointerState` struct: `present`, `buttonDown`, `ray` (world-space `Ray`, used for picking/LOOKAT), `screenX`/`screenY` (normalized cursor, x right / y up), and `revision`. Navigation forms its drag deltas from `screenX`/`screenY` — the camera-independent screen cursor the consumer feeds via `ctx.setPointerScreen(x, y)` — not from the ray. The ray is recomputed from the camera each frame, so using it would feed orbit back on itself (a single click spins the view) and scale rotation by the scene's near-plane size. See [Pointing System](system-pointing.md) for how the consumer populates this.

- `X3DExecutionContext::keys()` — `KeyState` holding set via `ctx.keys().setKey(kKey*, bool)`. FLY mode polls `ks.isHeld(kKeyForward)` etc. each tick. See [Key-device sensors](system-keydevice.md).

- `X3DExecutionContext::viewpointOffset(vp)` / `setViewpointOffset(vp, off)` — reads and writes the `ViewpointOffset` (a `Mat4 local`) for a given viewpoint node. Navigation accumulates the orbit / fly / lookat delta here; it is composited as `worldOf(vp) · authoredPose · navOffset · headPose` by the execution context to form the final camera matrix.

- `X3DExecutionContext::pick(ray, layer)` — used by LOOKAT on a button-down edge to find the picked node in the active layer, with that layer's pointer ray (`PointerState::rayFor`). Returns a `PickResult` with `hit`, `node`, and a world-space hit point.
- Navigation applies to `LayerSet.activeLayer` only: `boundViewpoint()` and `boundNavigationInfo()` answer for that layer (§35.4.2). Switching `activeLayer` leaves every layer's view where it was; in WALK and FLY the avatar is checked against the geometry of the layer it arrives in, as at a bind.

- `X3DExecutionContext::worldBounds(node)` — returns the world-space `Aabb` of the picked node; LOOKAT uses the bbox center and half-diagonal to compute the framing standoff distance.

- `X3DExecutionContext::writeField(vp, "centerOfRotation", …)` — LOOKAT writes `centerOfRotation` on the Viewpoint node (as a field event, not a bypass) so that subsequent EXAMINE sessions orbit the newly framed pivot (§23.4.4); the new centre replaces any panned pivot.

- Mode resolution rule — `resolveNavigationMode(nav)` (`NavigationMode.hpp`) iterates `nav->getType()` and returns on the first recognized value (`NONE`, `EXAMINE`, `FLY`, `WALK`, `LOOKAT`, `EXPLORE`, `ANY`). `ANY` maps to `EXAMINE`; unrecognized values are skipped. An empty list or no bound `NavigationInfo` gives `EXAMINE`.

- `X3DExecutionContext::setPointerModifiers(bits)` — the held `kModifierShift`, `kModifierCtrl` and `kModifierAlt` keys, stored in `PointerState::modifiers`. `pointerReservedForNavigation()` is true while Shift is held in EXPLORE; the Pointing System and the Anchor System then leave the pointer to navigation (§23.4.4: Shift overrides pointing-device sensors).

### EXAMINE orbit algorithm

- Drag deltas in normalized-screen units change the eye's azimuth about the
  viewpoint's +Y and its elevation. Elevation stops just short of the poles
  (the pitch limit FLY uses), so a drag never turns the view over.
- A view from straight above or below the pivot has no azimuth. The orbit then
  starts from the side the bottom of the view points to.
- The eye is rotated about `centerOfRotation`; `commitEye` recomputes the
  offset so the effective local eye becomes the new position/orientation pair.
- `centerOfRotation` is 0 0 0 by default, which swings a scene far from the
  origin out of view. With `setOrbitScene(true)` such a viewpoint turns about the
  centre of the visible scene instead, as `viewAll` finds it. A `0 0 0` in the
  file is not told apart from the default. The centre holds for the length of a gesture, and the
  next gesture takes it again. The [browser](../desktop-browser.md) and the web
  viewer turn this on; the standard gives the origin (§23.3.1), so the runtime does not.
- Angular sensitivity: dragging one full screen unit (the whole viewport
  width/height) maps to `π` radians (`kRotScale`) — scene-scale independent,
  since the screen cursor is normalized.

### EXPLORE (§23.4.4)

EXPLORE orbits like EXAMINE, with the modifiers selecting the other gestures:

| Input | Effect |
|---|---|
| Drag | Orbit about the point of rotation |
| Ctrl + drag | Zoom toward the point of rotation (`3 × dy` of zoom per screen unit) |
| Alt + drag | Pan |
| Shift + click | Pick the pointer ray; the hit point becomes `centerOfRotation` (written as a field event, geo-aware) and the eye moves 20% of the way toward it. Pointing-device sensors and Anchors under the pointer do not activate. |

### Gestures, viewAll and reset

With [host views](system-viewdependent.md#multiple-views), a full pivot pan
covers the union of the walls at pivot depth, measured separately across and up.
`viewAll` and LOOKAT fit the bounding sphere between the outer edges of that
union, shifting the eye for an off-centre wall. The envelope spans any gaps
between walls. Refresh the world-to-clip matrices when the viewer moves.

Without host projections the Viewpoint supplies the extents.

- Pan offsets a pivot held with the user offset, so EXAMINE keeps orbiting the
  point that was under the view centre. The pan distance per screen unit is the
  visible span at the pivot (perspective) or the OrthoViewpoint extent.
- `viewAll` follows §23.4.6: it takes the union of the scene roots' world
  bounds, sets `centerOfRotation` to its centre, aims the view at it, and backs
  off to `radius / sin(fov/2)`. An OrthoViewpoint instead gets `fieldOfView`
  set to `±radius` about the centre. No collision checks run. The
  `Viewpoint.viewAll` field does this when the viewpoint binds with the field
  TRUE and when the field changes from FALSE to TRUE; changing it to FALSE does
  nothing. `viewAll()` on the system does it on request.
- The near and far clip distances are on `CameraDesc` (`cameraOf`):
  `nearDistance` and `farDistance` when positive, otherwise `avatarSize[0] / 2`
  and `visibilityLimit` ([extract](extract.md#camera-data)).

### FLY flight algorithm

- FLY holds the orientation as yaw/pitch scalars (`flyYaw_`/`flyPitch_`) and
  reconstructs `q = Rpitch · Ryaw` each step — roll-free by construction (Ryaw
  is about world-up; Rpitch is about the yawed horizontal right).
- Drag accumulates the scalars (`-dx * kRotScale` yaw, `-dy * kRotScale`
  pitch); pitch is clamped to ±(π/2 − ε) to prevent gimbal flip.
- On mode switch or viewpoint bind change, the scalars are re-decomposed from
  the current effective orientation via `decomposeLookRotation` (forward
  direction → yaw/pitch). Within about half a degree of straight up or down
  the yaw comes from the camera's right axis, which rounding cannot turn round.
- Held forward/back keys translate along the effective view direction,
  left/right keys strafe, all scaled by `NavigationInfo.speed * dt` (§23.4.4).
  `setMove` up travel is along +Y of the viewpoint's coordinate system, which
  the view's pitch does not tilt (§23.3.1).
  `setMove` adds to the keys; each axis is clamped to [-1, 1]. Zoom and pan
  add a one-off impulse of travel.
- Speed of zero locks position.

### Collision, WALK and terrain following (§23.4.2, §23.4.4)

FLY and WALK moves are collision-checked; EXAMINE orbits and LOOKAT transitions are not. `NavigationInfo.avatarSize` gives the collision radius, the eye height above the terrain and the step height (defaults 0.25, 1.6, 0.75); like `speed`, it is scaled by the bound Viewpoint's transform hierarchy.

- Blocking. The user's movement sweeps the avatar along the motion direction, including the lower body above the step plane in WALK. It stops at the first surface that touches the avatar radius and then slides: the part of the move along the surface continues, itself checked for collision, over at most four surfaces in one tick. In a corner it follows the line where two surfaces meet, or stops. WALK slides level. A move straight into a surface ends there. The avatar stays short of a surface by the rounding of the coordinates (about 2 micrometres near the origin, 2 millimetres 1 km away), so the next move starts in front of the surface.
- Scene motion. A viewpoint moved by the scene, through its own fields or an ancestor Transform, passes through geometry in every mode; the eye stays where the scene puts it. Contact is still sampled where it arrives.
- Viewpoint destinations. The initial bind, an instantaneous jump, and the completion of an animated bind check the avatar at the destination in WALK and FLY (§7.2.2: as if the user had navigated there). The other modes let the user pass through geometry, so they keep the authored pose. An overlap moves the eye to surface clearance through the viewpoint's user offset and reports contact there. Jumps skip obstacles between their endpoints (§23.3.1).
- What collides. `PickSystem::castCollidable` applies the Collision rules: all geometry collides except line and point geometry; a Collision with `enabled` FALSE removes its whole subtree, nested Collision nodes included; a Collision with a `proxy` collides only through the proxy; a Switch contributes its chosen child and an LOD the level displayed to the canonical viewer. Billboards collide unrotated. A ParticleSystem collides by its live QUAD, TRIANGLE or GEOMETRY particles ([Particle systems](particles.md)). A pick sensor's `pickTarget` and `pickedGeometry` are not placements.
- Cost. `CollisionIndex` keeps a world box for every placement whose geometry could collide, in every Switch, LOD and Collision branch, so a query tests only what the avatar can reach. See [Collision index](#collision-index).
- Events. When contact with geometry inside enabled Collision nodes begins, each enclosing group gets `isActive` TRUE and `collideTime`. `isActive` FALSE follows when the collision no longer occurs. Geometry outside any Collision node blocks but fires nothing.
- Contact without a move. An avatar already within `avatarSize[0]` of the geometry collides too, and a stationary avatar resting against it stays in contact. FLY and WALK probe that distance around the eye along the viewpoint's axes (WALK leaves out up and down) on the first tick, and again whenever world placements or the scene structure change. Geometry moved into a still avatar so collides in the next tick, once its placement is propagated. A scene without a Collision node skips the probe; a Collision added at run time counts from the next tick.
- WALK. Motion stays in the viewpoint-local horizontal plane. Each tick a downward ray keeps the eye `avatarSize[1]` above the ground: rising ground (a step no taller than `avatarSize[2]`; taller ones were blocked) lifts the eye at once, and falling integrates gravity (9.81, scaled into the viewpoint frame) until the eye is back at height. A bind, a layer switch and a mode change start from rest. With no ground below, the avatar hovers.

### Collision index

| Event | Effect |
|---|---|
| First query after the hierarchy changes | Builds the index, in about the time of one walk of the scene |
| Transform and geometry writes | Update the boxes they affect, including writes of the current tick that are not propagated yet |
| Collision, Switch and LOD fields | Read on each query |
| A direct C++ setter that bypasses the context | Reaches the index only with a later change. Call `markBoundsChanged` for geometry changed that way |

The query walks the whole scene instead:

- while a node reference or `visible` written in the current tick is not propagated;
- for a scene over the walk's visit limit, or with more than 4,000,000 stored path steps.

A mesh is tested through the boxes of its `PickMesh`. At a viewpoint destination every triangle is
tested, since each counts toward whether the avatar is inside.

### LOOKAT transition

- On button-down edge, the system picks the ray (`ctx.pick`), computes the
  target world position as `bbox_center - dir * (radius / tan(fov/2))`,
  converts to viewpoint-local frame, and starts a linear
  position/`slerp`-rotation animation from the current effective eye to the
  target.
- The view keeps the viewpoint's +Y up (§23.3.1).
- With an OrthoViewpoint the transition also changes `fieldOfView` to
  `±radius`, since distance does not change what an orthographic view shows.
  Host projections keep their own extents.
- The transition reads `NavigationInfo.transitionTime` when it starts, using
  one second when no NavigationInfo is bound.
- `TELEPORT` transition type completes in a single tick.
- `transitionComplete` is posted to the bound `NavigationInfo` at the end.

## Related

- [Execution context](execution-context.md)
- [Viewpoint Bind System](system-viewpointbind.md)
- [Pointing System](system-pointing.md)
- [Architecture](../../explanation/architecture.md)

- ISO/IEC 19775-1:2023 §23.2.3 (navigation relative to viewpoint location), §23.3.1 (centerOfRotation + up-vector convention), §23.4.4 (NavigationInfo type list / mode semantics / LOOKAT / FLY / NONE), §23.4.6 (Viewpoint fields, viewAll), Annex G.3 (informative arrow-key mapping)
