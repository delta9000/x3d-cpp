---
title: Viewpoint binding
summary: Binding stacks for Viewpoint, NavigationInfo, Background, and Fog — ISO 19775-1 §23 bind semantics, bind-time offset rules, and animated viewpoint transitions.
tags: [subsystem, viewpoint, binding-stack, navigation-info, background, fog]
updated: 2026-12-23
related:
  - ../../explanation/architecture.md
  - system-navigation.md
  - system-viewdependent.md
  - execution-context.md
  - event-cascade.md
---

# Viewpoint binding

The Viewpoint Binding System implements the ISO/IEC 19775-1 §23.3.1 "Viewpoint
binding" rules for all four bindable categories: Viewpoint (and OrthoViewpoint),
NavigationInfo, Background, and Fog. It owns the per-category LIFO binding
stacks, the default-bind pass that runs at scene load time, the bind-time offset
protocol (jump / retainUserOffsets / stored relative transform), and the animated
viewpoint transition.

## Purpose

X3D defines a shared "binding stack" for each category of bindable node. At most one node per category is bound at any time; `set_bind TRUE` pushes a node to the top and makes it the active entry; `set_bind FALSE` pops it and restores the previous top.

## Behavior

The subsystem realises this protocol and enforces three additional invariants required by the spec:

- Authored fields are never mutated by navigation or by a bind (§23.2.3). The user offset is process-local runtime state kept separately in
  `ViewpointOffset`, accumulated in `viewpointOffset(vp).local` inside
  `X3DExecutionContext`.

- Bind-time offset rules: when a viewpoint becomes bound,
  `ViewpointBindSystem` decides what happens to its stored offset based on
  `jump` and `retainUserOffsets`. If `jump=false` the effective camera does not
  move across the bind; if `jump=true` and `retainUserOffsets=false` the offset
  is reset so the camera snaps to the authored pose; if `retainUserOffsets=true`
  on the viewpoint or on an enclosing ViewpointGroup (§23.4.7) the stored
  offset is left in place.

- Animated transitions: unless the governing `NavigationInfo` has
  `TELEPORT` as its first recognised `transitionType` token (unknown tokens
  are skipped) or `transitionTime = 0`, the effective camera
  animates from the old position/orientation to the new one over `transitionTime`
  seconds, starting from the bind's timestamp: the camera has moved
  (t - bindTime) / transitionTime of the way at each tick, and reaches the new
  pose, with `transitionComplete`, at the first tick at or after the end.
  The transition leads to the viewpoint's current pose, so one that moves
  meanwhile is still reached. Head tracking composes on top throughout.
  Animated and instantaneous transitions both post `transitionComplete` to the
  NavigationInfo. A rotation-only bind (same eye position, different
  orientation) also triggers the animation.

- A viewpoint unbound and bound again in one timestamp is bound anew: the
  offset rules apply to it.

- Timing: the bind rules run as a system ahead of the viewer readers (LOD,
  Billboard, the environmental sensors) in every systems pass of a tick, and
  again after the cascade. So a ProximitySensor sees a jump, a `jump=false`
  bind (no move at all) and each transition step in the timestamp they happen
  (§23.3.1 gives a jump's `enterTime` and `exitTime` the bind's timestamp).

A viewpoint's dedicated `navigationInfo` follows every bind transition of
the viewpoint, in any layer, in the same timestamp: `set_bind TRUE` when the
viewpoint becomes the top of its stack (by `set_bind`, or by a pop), and
`set_bind FALSE` when it leaves the top (unbound, or pushed down by another
viewpoint). `BindingSystem` posts these from the stack transition itself, so a
viewpoint bound and unbound within one timestamp passes both events on. At
load, `bindDefaults()` binds each layer's first viewpoint and then its
dedicated NavigationInfo, after that layer's first NavigationInfo and before
any event of the first timestamp.

The subsystem is split into three orthogonal layers, each independently testable:
`BindingStack` (pure LIFO stack logic), `BindingSystem` (scene enrolment,
default-bind, and `set_bind` handler wiring), and `ViewpointBindSystem`
(applies the offset rules and drives transitions, from a system placed ahead of
the viewer readers and from a post-cascade hook).

## Key files

| File | Role |
|---|---|
| `runtime/scene/BindingStack.hpp` | `BindingStack` — one bindable category's LIFO stack; top = bound node; emits `(node, bool)` events through a caller-supplied `Emit` callback on every transition |
| `runtime/scene/BindingSystem.hpp` | `BindingSystem` — owns one `BindingStack` per category; walks the scene on `enrollScene`, wires each bindable node's `set_bind` handler, default-binds the first of each category and the first viewpoint's dedicated NavigationInfo on `bindDefaults()`, and passes each viewpoint transition to its dedicated NavigationInfo |
| `runtime/events/ViewpointBindSystem.hpp` | `ViewpointBindSystem` + free function `attachViewpointBind` — installs the post-cascade hook and returns a `ViewpointBindStage` system that the caller adds ahead of the viewer readers (`attachStandardRuntime` does); applies jump/retainUserOffsets offset rules, starts/advances animated transitions |
| `runtime/events/ViewpointMarks.hpp` | `ViewpointMarks` — each layer's bind transition not yet applied, and when its viewer last jumped, landed or was framed by viewAll. The bind, navigation and view-dependent systems share it through `X3DExecutionContext::viewpointMarks()` |
| `runtime/events/ViewpointOffset.hpp` | `ViewpointOffset` — a single `Mat4 local` field: the per-viewpoint relative viewing transformation (§23.3.1); process-local, not part of the scene graph |
| `runtime/events/X3DExecutionContext.hpp` | Owns `BindingSystem bindings_`, `HeadPose head_`, and `std::unordered_map<X3DNode*, ViewpointOffset> offsets_`; exposes the full view-matrix seam and the binding query API consumed by renderers and navigation |

## Interfaces and seams

### Exposed interface

The subsystem exposes three distinct groups of API, all on `X3DExecutionContext`
(declared in `runtime/events/X3DExecutionContext.hpp`):

Binding queries (read-only; called by navigation, extract, rendering):

```cpp
X3DNode *boundViewpoint()       const; // top of the "Viewpoint" stack
X3DNode *boundNavigationInfo()  const; // top of the "NavigationInfo" stack
X3DNode *boundBackground()      const; // top of the "Background" stack
X3DNode *boundFog()             const; // top of the "Fog" stack
// Per-layer overloads (layer = LayerSet.layers entry, nullptr = layer 0):
X3DNode *boundViewpoint(const X3DNode *layer) const; // also NavigationInfo, Background, Fog
const X3DNode *activeLayer() const;              // LayerSet.activeLayer, nullptr = layer 0
const X3DNode *layerOf(const X3DNode *n) const;  // a node's layer
```

View-matrix and camera-space API (called by extract, navigation, picking):

```cpp
Mat4    viewMatrix()              const; // world->camera; effective = worldOf·pose·offset·head
Mat4    cameraPose()              const; // camera->world, built directly; viewMatrix() is its inverse
SFVec3f cameraWorldPosition()    const; // cameraPose() origin
SFVec3f cameraWorldUp()          const; // +Y of the camera frame in world space
Mat4    viewMatrix(const X3DNode *layer) const; // that layer's camera; also cameraPose/cameraWorldPosition/Up(layer)
CameraDesc cameraOf(const X3DNode *layer, std::size_t view = 0) const; // view matrix, fieldOfView or ortho extents, and clip
                                                 // planes: nearDistance/farDistance (§23.3.1), else the
                                                 // NavigationInfo avatarSize[0]/2 and visibilityLimit (§23.4.4)
std::vector<ViewpointDesc> viewpoints(const X3DNode *layer); // the layer's viewpoints, document order
std::vector<ViewpointDesc> sceneViewpoints();                // every layer's, document order
std::vector<ViewpointGroupDesc> viewpointGroupsOf(const X3DNode *vp); // enclosing ViewpointGroups, outermost first

const ViewpointOffset &viewpointOffset(X3DNode *vp) const;
void setViewpointOffset(X3DNode *vp, const ViewpointOffset &off);
```

The `viewMatrix()` formula is:

```
cam = worldOf(vp) · T(position) · R(orientation) · offset.local · T(head.position) · R(head.orientation)
cameraPose = cam
viewMatrix = cam⁻¹
```

With no bound Viewpoint the formula starts from `defaultViewerPose()`, the
Viewpoint default position (0 0 10), and head tracking composes after it.

An absolute host camera takes precedence over this formula:

```cpp
bool setViewerWorldPose(const Mat4 &cameraToWorld); // false: rejected, pose unchanged
void clearViewerWorldPose();
Mat4 boundViewpointWorldPose() const;
```

- Supply a finite rigid camera-to-world matrix (translation and rotation only)
  before ticking.
- Matrices with a projective bottom row, scale, shear, or a reflection beyond
  a 1e-3 tolerance are rejected; accepted matrices are re-orthonormalized.
- The override applies immediately, works without a bound Viewpoint, and
  survives viewpoint binds and `setHeadPose` calls until cleared.
- Camera queries and view-dependent systems use it; projection parameters
  still come from the bound Viewpoint.
- Head tracking, navigation, and bind transitions keep updating their stored
  state, and clearing the override resumes it.
- `boundViewpointWorldPose()` returns the ancestor frame and authored pose
  (including GeoViewpoint conversion), excludes offsets, tracking, and the
  override, and returns identity without a bound Viewpoint.
- Shared viewpoints use the first path.
- See
  [ADR-0065](../../explanation/decisions/0065-absolute-viewer-world-pose.md)
  and [ADR-0106](../../explanation/decisions/0106-unbound-viewer-default-pose.md).

Head-pose seam (called by the CAVE consumer per frame):

```cpp
void setHeadPose(const SFVec3f &pos, const SFRotation &ori);
const HeadPose &headPose() const;
```

Node removal (called when a scene node is deleted at runtime):

```cpp
void removeBoundNode(X3DNode *node); // behaves as set_bind FALSE → pops the stack
```

Wire-up (called once after `buildSceneGraph`):

```cpp
// In ViewpointBindSystem.hpp — registers the post-cascade hook:
void attachViewpointBind(X3DExecutionContext &ctx);
```

### Seam points

- Post-cascade hook — `attachViewpointBind` calls
  `ctx.addPostCascadeHook(...)`, passing a shared `ViewpointBindSystem` instance.
  `X3DExecutionContext` stores all hooks in `postCascade_` (a
  `std::vector<std::function<void(X3DExecutionContext&)>>`) and calls them after
  every cascade drain in `tick()`. This is the same hook slot used by
  `ScriptSystem` for `eventsProcessed()`.

- BindingSystem ↔ execution context decoupling — `BindingSystem` never
  includes `X3DExecutionContext.hpp`. It receives a `Poster` callback
  (`std::function<void(X3DNode*, std::string, std::any)>`) and a `Clock`
  callback (`std::function<double()>`) on `enrollScene`; in production these
  forward to `ctx.postEvent` and `ctx.now()`. This keeps `BindingSystem` free of
  include cycles with the context.

- BindingStack ↔ BindingSystem decoupling — `BindingStack` never touches
  field values. Callers supply an `Emit` callback that is called with
  `(node, true/false)` on every bound/unbound transition; `BindingSystem` wires
  this to post `isBound` and `bindTime` events back through the cascade.

- On a verified tree the execution context can supply bindables in preorder.
  The field-aware walk handles RenderedTexture exclusions and initial
  viewpoint fragments. Inline bindables can receive events, but the
  containing scene chooses the initial stacks from its own nodes.

- Default bind at load time — `BindingSystem::bindDefaults()` writes
  `isBound` and `bindTime` directly via reflection (bypassing the event cascade)
  because at load time no cascade is active. This is the §23.3.1 "during loading"
  case; the spec requires `bindTime` to be emitted even here. The events follow
  once: `X3DExecutionContext::sendInitialBinds` sends `isBound` TRUE and
  `bindTime` for each node still bound (§7.2.2), in a
  timestamp of their own just before `now()`, so inputs queued for the first tick
  come after them. A `RuntimeSession` with Script engines sends them when it is
  created, after the Scripts' `initialize()` calls. Any other context sends them
  as its first tick starts.

- ViewpointBindSystem ↔ NavigationSystem — `ViewpointBindSystem` reads
  `NavigationInfo.transitionTime` and `transitionType` via
  `geombounds::getField`. The NavigationSystem consumes
  `boundNavigationInfo()` independently; the two systems do not include each
  other.

- CAVE consumer head-pose — `ViewpointOffset` is explicitly documented as
  process-local (not serialized to the scene graph), so each CAVE wall process
  owns its own offset map and head pose while receiving the same authored
  viewpoint fields from the master. See `runtime/events/ViewpointOffset.hpp`.

## Layers

Each §35 layer has its own four stacks (§35.2.3). Layer 0 is the content outside
the root `LayerSet`; every `LayerSet.layers` entry is a separate layer (see
[Layering](layering.md)).

| Rule | What the SDK does |
|---|---|
| Stack key | `BindingSystem` keys stacks on (layer, category). The layer comes from `X3DExecutionContext::layerOf`, which is rebuilt after topology changes. |
| Default bind | `bindDefaults()` binds the first node of each category in each layer, then each layer's first viewpoint's dedicated NavigationInfo. |
| `set_bind` | Pushes or pops the node in its own layer's stack only. |
| Queries | `boundViewpoint()` and the other no-argument queries answer for `LayerSet.activeLayer`. The `(layer)` overloads answer for any layer. |
| Bind rules | Offset rules and transitions run for every layer, with that layer's NavigationInfo. Changing `activeLayer` binds nothing: no transition starts and no offset is dropped. |
| Navigation | `NavigationSystem` moves only the active layer's Viewpoint. |
| Camera | `viewMatrix(layer)` for a layer other than the active one is `(worldOf(vp) · pose · offset.local)⁻¹`. Head pose and `setViewerWorldPose` apply only to the active layer. |

## Related

- [Architecture](../../explanation/architecture.md)
- [Execution context](execution-context.md)
- [Navigation](system-navigation.md)
- [View-dependent behavior](system-viewdependent.md)
- [Event cascade](event-cascade.md)
