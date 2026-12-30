---
title: Pointing-device sensors
summary: TouchSensor and drag sensors (PlaneSensor, SphereSensor, CylinderSensor) — pointer hit-test, grab lifecycle, and drag math, wired through the pointer input seam.
tags: [subsystem, pointing, touchsensor, drag, plane-sensor, sphere-sensor, cylinder-sensor, events]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - sensors.md
  - system-keydevice.md
  - dirty-bounds-transform.md
  - execution-context.md
  - event-cascade.md
  - ../runtime-session.md
---

# Pointing-device sensors

## Purpose

This subsystem drives the four X3D pointing-device sensors — `TouchSensor`, `PlaneSensor`, `SphereSensor`, and `CylinderSensor` — from a world-space pointer bearing supplied by the consumer (embedder) each tick.

## Behavior

It owns three concerns:

1. Pick resolution. Each pointer update asks `PickSystem` for the closest hit on an active `Switch`/`LOD` path, then finds every enabled sensor tied at the lowest group on that path (§20.2.1, §20.2.3). An Anchor counts as a sensor there: the sensors in the groups above it are ignored, and those directly in it are tied with it.
2. Grab lifecycle. A button-down edge activates all tied lowest sensors, each with its own drag state; together they own pointer motion until button-up (§20.2.1). Other sensors receive no events during the grab.
3. Per-sensor behavior dispatch. Within the grab the system dispatches to the appropriate pure drag-math function (`planeDrag`, `sphereDrag`, `cylinderDrag`) or emits `TouchSensor` hit outputs. On deactivation it applies `autoOffset` for drag sensors (§20.2.2).

While Shift is held and the bound NavigationInfo selects EXPLORE, the pointer belongs to navigation (§23.4.4): no sensor or Anchor activates on a press (`X3DExecutionContext::pointerReservedForNavigation`). A grab already in progress continues.

The pure drag geometry lives in three header-only functions under `runtime/events/drag/`; `PointingSensorSystem` itself holds no per-motion geometry — only the cross-tick activation state and the dispatch.

## Key files

| File / directory | Role |
|---|---|
| `runtime/events/PointingSensorSystem.hpp`, `runtime/events/PointingSensorSystem.cpp` | The system tracks hover and grabs across ticks and dispatches touch and drag events. |
| `runtime/events/AnchorSystem.hpp` | Resolves the innermost Anchor on a pick path and tracks presses through release |
| `runtime/events/X3DSceneBridge.hpp` / `.cpp` | Installs the selected interaction systems and exposes the shared sensor resolver |
| `runtime/events/PointerState.hpp` | Plain-data snapshot of the pointer for one frame (`Ray`, `buttonDown`, `present`, Shift/Ctrl/Alt `modifiers`, monotonic `revision()`) |
| `runtime/events/drag/PlaneDrag.hpp` | Pure PlaneSensor drag math: tracking-plane intersection + per-component clamp (§20.4.2) |
| `runtime/events/drag/SphereDrag.hpp` | Pure SphereSensor drag math: virtual-sphere intersection + relative rotation composed with offset (§20.4.3) |
| `runtime/events/drag/CylinderDrag.hpp` | Pure CylinderSensor drag math: disk/cylinder mode decision + Y-axis angle + clamp (§20.4.1) |
| `runtime/scene/PickSystem.cpp` | Ray pick over cached geometry placements; checks live `Switch`/`LOD` selection and `Layer.pickable` on each path, then broad/narrow phase; produces hit point, normal, tex coord, and `PathKey` |
| `runtime/scene/DrawnRegion.hpp`, `runtime/scene/DrawnRegion.cpp` | `DrawnRegion`: the part of the surface that shows the content of a path. `PointerSight`: the picture position a ray stands for, and the ray through it in another region |
| `runtime/events/X3DExecutionContext.hpp` | Context that owns `PointerState` and exposes `setPointer` / `setPointerButton` / `setPointerPresent` / `setPointerLayerRays` + `pick()` / `pickPointer()` / `worldOf()` to the system |

## Interfaces and seams

### Consumer input seam

The embedder (renderer) drives pointer input between ticks via three methods on `X3DExecutionContext`:

```cpp
// All three bump PointerState::revision, which the system uses to skip
// unchanged ticks (§20.4.4 — isOver events fire only on motion).
ctx.setPointer(const Ray &worldRay);        // world-space bearing
ctx.setPointerButton(bool down);            // primary button state
ctx.setPointerPresent(bool present);        // pointer in active region
```

| Rule | What the SDK does |
|---|---|
| Button changes are queued | Each change of `setPointerButton` is kept in `PointerState::edges` with the ray, layer rays, presence and modifiers of that moment. Call it for every press and release as it happens, after `setPointer` for that position. |
| One change per tick | A field sends at most one event per timestamp (§4.4.8.3), so each tick sees the oldest queued change, then the latest state once the queue is empty. A press and release between two ticks give `isActive` TRUE in one tick and `isActive` FALSE with `touchTime` in the next; a drag shorter than a frame starts at the press position and ends with the release. |
| Queue bound | At most `PointerState::kMaxEdges` (64) changes wait; past that the oldest press and release are dropped together. |
| Outputs need movement | `hitPoint_changed`, `hitNormal_changed`, `hitTexCoord_changed`, `trackPoint_changed` and the drag value are sent when the ray changes (`PointerState::motion`), or when a TouchSensor newly comes under the pointer, not on a press or release that stands still (§20.4). |
| Frame at activation | A drag sensor keeps the sensor frame and intersection point of its press, so a sensor inside the Transform it drives follows the pointer without feedback (§20.4.2, §20.4.3). |
| Disabling | A sensor disabled while the pointer is over it sends `isOver` FALSE in that tick, an active one also `isActive` FALSE, and then nothing until it is enabled (§20.4.4). Enabled again under the pointer, it reports `isOver` at the next pointer change. |
| Held button | While the button is held after a press that activated no sensor (made off its geometry, or while it was disabled), an enabled sensor still sends `isOver` and hit outputs; it activates only on a fresh press (§20.2.1, finding `PDS-HOVER-WHILE-HELD`). |
| Between ticks | `ctx.pointerState()` is the latest state; during a tick it is the state that tick's systems see. |

### Layers

With a `LayerSet`, each drawn layer has its own camera and region, so one window
position is a different world ray in each layer. The consumer passes them all:

```cpp
// One entry per drawn, pickable layer under the pointer, built with
// cameraRay(layerDesc.camera, viewportRegion(layerDesc.viewport, W, H), px, py).
ctx.setPointerLayerRays(std::vector<PointerState::LayerRay>{{layer, ray}, ...});
```

| Rule | What the SDK does |
|---|---|
| Lifetime | The rays stay until the next `setPointerLayerRays`, and `setPointer` leaves them alone. With `untilNextPointer` true, the next `setPointer` drops them; `RuntimeSession::setPointer` passes its rays that way. |
| Topmost first | Pass the rays bottom layer first, in `SceneExtractor::layers()` order. `ctx.pickPointer()` tries them from the last (the top layer) and returns the first hit, so a miss falls through to the layer below. |
| Restricted pick | `ctx.pick(ray, layer)` hits only that layer's geometry. `ctx.pick(ray)` hits any drawn, pickable layer. |
| Unlisted layers | Geometry in a layer absent from `order` is never hit. A layer with `visible` FALSE is still picked while `pickable` is TRUE (§35.4.2). |
| `pickable` FALSE | The layer is skipped, so the pick reaches the layer below (§35.3.1). |
| Drag | A grab tracks its layer's ray (`PointerState::rayFor(layer)`). A host can supply a bearing with `pickDistance = 0` outside the viewport to continue the drag. |
| Occurrence frames | A sensor takes its frame from the pick path (`ctx.worldOf(sensor, pick.path)`): a DEF/USE'd sensor reports `hitPoint_changed`, `hitNormal_changed` and drag outputs in the coordinates of the occurrence that was picked (§20.2.1), and one under a LayoutGroup, LayoutLayer or ScreenGroup in its layout coordinates (see [Layout](layout.md)). |
| Clip distance | A positive `LayerRay.pickDistance` limits hits to that world distance from the ray origin. The default is unlimited. |
| The picture | Setting a ray also keeps the camera of that moment, so that a camera which moves in the next tick does not move the pointer in the picture. With views of `setViews`, it is the camera of the first view whose picture the ray falls in, so for an inset over a wider view from the same eye name the view in `pickAll`. `LayerRay.picture` names another camera and size; from C it is always what the library kept. |
| No layer rays | `pickPointer()` is `pick(ray)` with the single `setPointer` ray. |

`PickResult.layer` names the hit's layer (nullptr for layer 0).

The `Ray` carries a world-space origin and direction. The consumer is responsible for constructing this from its viewport / window coordinates before calling `tick`.

For [host views](system-viewdependent.md#multiple-views), obtain the navigation
camera with `ctx.cameraOf(ctx.activeLayer(), i)`. Pass lower-left pixel coordinates
to `cameraRay(camera, region, px, py, &range)`. The host size takes precedence
over the region size. The ray starts on the near plane and `range` gives the
distance to the far plane, including infinity. Without a usable host projection
the Viewpoint supplies the ray and leaves `range` untouched.

### PointerState

`PointerState` is a plain struct owned by `X3DExecutionContext`. `PointingSensorSystem` reads it via `ctx.pointerState()` each tick and skips processing when `ps.revision == lastRevision_`. `X3DExecutionContext::tick` takes the tick's state from the front of `edges` before the systems run.

A scene without pointing-device sensors is not picked. `attachInteraction` offers the system every
scene node, and when none is a pointing-device sensor the system skips `ctx.pickPointer()`, which a
consumer that feeds the pointer every frame would otherwise run on every tick. A system registered
directly with `addSystem` has taken no inventory and always picks. With sensors, the pick is
index-backed (see *Lazy pick index* below), so on an unchanged scene it costs only the broad phase
over candidate leaves.

```cpp
struct PointerState {
    Ray  ray;
    bool buttonDown = false;
    bool present    = false;
    unsigned long revision = 0;   // monotonic; bumped by every setter
    unsigned long motion = 0;     // bumped by setRay / setLayerRays only
    std::vector<PointerState> edges; // queued button changes, oldest first
    void setRay(const Ray &);
    void setButtonDown(bool);     // queues an entry when the state changes
    void setPresent(bool);
};
```

### Host-owned navigation

Select pointing sensors and Anchors independently of SDK navigation. Use
`interactionTargets` with an existing pick to decide whether the SDK can
handle a fresh press.

```cpp
sdk::SessionOptions options;
options.interaction.pointingSensors = true;
options.interaction.anchors = true;
auto session = sdk::RuntimeSession::create(std::move(document), options);
const auto hit = session->context().pick(worldRay);
const auto targets = session->interactionTargets(hit);
if (!targets.sensors.empty() || targets.anchor) {
    // Claim the trigger, then feed the pointer ray and button through context().
}
```

| `InteractionTargets` member | Shared resolution rule |
|---|---|
| `sensors` (`std::vector<X3DNode *>`) | All enabled sensors tied at the deepest applicable group, including `GeoTouchSensor`, with duplicates removed in child traversal order |
| `anchor` (`X3DNode *`) | The innermost Anchor on the pick path |

A miss gives an empty vector and a null pointer. Each member is empty when its
corresponding SDK system is absent or the pick has no candidate for it.
The result contains both when a sensor lies in the Anchor or in a group below it;
the sensors above an Anchor are left out. A sensor directly in the Anchor is tied
with it, so a press activates both; a sensor in a group below takes the press
alone (§20.2.1). A held Anchor press has priority over SDK navigation.

The query reads current enablement without changing hover, pointer or grab
state. It describes a fresh press. An existing grab keeps its own targets, and
changes between the query and tick can affect activation. The sensor-only
`pointingSensors(pick)` query remains available independently of installation.

Use a current pick from this session. Picks and returned node pointers borrow
scene storage; discard them before removing their nodes or destroying the
session. Re-pick after scene changes that affect the hit or path. See
[SessionOptions](../runtime-session.md#behavior-and-input) for the
`interaction` flags and Anchor callbacks, and
[ADR-0084](../../explanation/decisions/0084-independent-interaction-systems.md)
for the installation and arbitration decision.

Low-level hosts can call
`x3d::runtime::attachInteraction(scene, ctx, options, anchorHandler, baseUrl)`
after building the scene graph and before the first tick. Both `anchorHandler`
(`AnchorActivationHandler`) and the fallback `baseUrl` default to empty.
Repeated setup calls install each system once and keep the first Anchor
handler and base. Installation preserves sensor, Anchor, navigation order
across calls. The return value is the requested navigation system, or null
when `options.navigation` is `false`.
Use `x3d::runtime::resolveInteractionTargets(ctx, pick)` to run the same
query with a low-level context.

The cases in `runtime/extract/tests/pointing_without_navigation_test.cpp` run in
`x3d_extract_tests` and cover opt-in installation, sensor and Anchor target
agreement, and pointer arbitration.

### Selecting placements

`sdk::RuntimeSession::pickAll(ray, capacity)` returns `sdk::PickHits`.
Omit the ray or pass `std::nullopt` to use the present pointer. An absent
pointer yields no hits. With per-layer rays, the topmost layer with a hit
within its clip distance supplies the results. A supplied world ray works
independently of pointer input.

```cpp
auto picks = session->pickAll(worldRay, 1);
if (!picks.budgetExceeded && !picks.hits.empty()) {
    const sdk::PickHit &nearest = picks.hits.front();
    auto targets = session->interactionTargets(nearest);
}
```

`total` counts the nearest surface of every hit placement. The `hits` vector
holds up to `capacity` of them, nearest first with depth-first traversal order
breaking ties. By default it holds all hits. `budgetExceeded` flags a partial
walk. The query uses the same placement index, active paths and surface tests
as `pickClosest`. It keeps testing behind the first hit to count the rest.

Each `PickHit` extends `PickResult` with the last extracted feed's `itemId`
and `steps`. The extractor looks up the full `path` and returns
`sdk::kInvalidRenderItemId` for a path absent from the live feed.
Each `PickPathStep` identifies the node, field and index at that occurrence.
An empty field indexes scene roots. At an Inline mount, `inlineScene`
identifies the child scene. At a PROTO primary, `protoInstance` identifies
the instance. Nodes and scope data borrow scene storage. Re-pick after
scene changes. See also [Selecting placements in C](../c-api/sessions.md#selecting-placements).

### PickSystem seam

`PointingSensorSystem` does not traverse the scene graph itself. It calls `ctx.pickPointer()` (which delegates to `PickSystem::pickClosest`) to get a `PickResult`:

```cpp
struct PickResult {
    bool            hit      = false;
    X3DNode        *node     = nullptr;   // geometry-bearing node
    SFVec3f         point    {0,0,0};     // world-space hit point
    float           distance = 0.0f;      // from the ray's origin
    extract::PathKey path;                // root through the geometry-bearing node
    SFVec3f         normal   {0,0,0};    // world-space surface normal
    SFVec2f         texCoord {0,0};      // surface tex coord (not spatially transformed)
    const X3DNode  *layer    = nullptr;   // the hit's §35 layer (nullptr = layer 0)
    X3DNode        *geometry = nullptr;   // Shape.geometry for a Shape
    uint32_t triangleIndex   = UINT32_MAX;
    SFVec3f barycentric      {0,0,0};
};
```

The resolution walk uses `path` to locate sensor siblings (§20.2.1 "lowest enabled sensor").
The triangle test retains the zero-based triangle ordinal and the three
weights in index order used for texture interpolation. Other surfaces
leave `triangleIndex` at `UINT32_MAX` and the weights at zero.

`ctx.worldOf(node)` (delegating to `PickSystem::worldOf`) retrieves the accumulated world matrix of a node's first placement. `ctx.worldOf(node, path)` gives the frame of the placement the path runs through; the system uses it to transform hit point and normal into the sensor's local frame for `hitPoint_changed` / `hitNormal_changed` emission.

The private narrow phase returns an optional hit with distance, normal, and
texture coordinates. A miss returns an empty optional.

| Geometry | What the ray meets |
|---|---|
| Sphere, Cone, Cylinder, Box | The analytic surface |
| Every other surface | Its triangles, as `buildLocalMesh` tessellates them. A session's Text uses the host's `fontMetrics` and `fontShaper`: one quad per glyph |
| Volume data nodes | The box of `dimensions` |
| Line and point geometry | The lines and points themselves, within a few pixels ([below](#lines-and-points)) |
| Geometry with no mesh (an external type, a grid over `maxMeshVertices`) | The local bounding box, with a normal from the box face and texture coordinate (0, 0) |

#### What a pick leaves out

| Cut | What the ray does |
|---|---|
| ClipPlane (§11.4.1) | Goes through what the enabled planes in scope cut away, and meets the inside of a shape they open. The scopes and the limit of six are those of `RenderItem::clipPlanes`. The cut face of a volume is hit; surfaces have none |
| LayoutLayer (§36.4.3) | Misses content outside the layer's layout rectangle |
| Viewport node, `LayoutGroup.viewport` (§35.4.3) | Misses content drawn elsewhere on the surface. Content of the region is met along the region's own ray, since it is drawn with its own projection ([ADR-0035](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md)) |

The last two need the position in the picture, which `PointerSight` works out from the ray, the
layer's camera and the surface size. A ray that is no line of sight of that camera has none, such as that of a tracked wand or of a
camera the host keeps to itself: it meets the content where it stands in the world.

For content met along a region's own ray, `distance` is where the given ray is as deep as the hit,
so hits in different regions sort as they are drawn. A drag keeps the region and the view it began in, and stands still while the pointer has no
position in the picture. Avatar
collision and the pick sensors ignore all three cuts.

#### Lines and points

IndexedLineSet, LineSet, PointSet, Polyline2D, Polypoint2D, Arc2D, Circle2D and
NurbsCurve have no surface for a ray to cross. A pick hits one that passes
within a radius of the ray:

| | Radius in pixels |
|---|---|
| Line | 3, or half of `LineProperties.linewidthScaleFactor` if that is more and `applied` is TRUE |
| Point | 3, or half the size that `PointProperties` gives it at its distance if that is more |

The size of a pixel comes from the camera of the layer, the surface
(`setSurface()`) and the Viewport regions on the path. Under a perspective
camera it grows with the distance from the ray's origin, so a wand that points
away from the eye has the same angular tolerance. `point` is on the line, at
the place closest to the ray, `normal` faces the ray, and `texCoord` is (0, 0).
The nearest hit wins, so a line can be picked in front of a face that the ray
itself crosses. Avatar collision ignores this geometry.

An X3D 4.1 GaussianSplats node is a placement of its own (no Shape). It is hit
at the nearest entry into a splat's one-sigma ellipsoid, with no texture
coordinate, and skipped while its `pointerEvents` is FALSE (read on every pick;
see [Gaussian splats](extract-splats.md)).

A ParticleSystem is hit on its live particle triangles (QUAD, TRIANGLE and
GEOMETRY particles; POINT, LINE and SPRITE are not pickable). Its mesh
is read from the particle simulation only when the ray meets the box of the
live particles ([Particle systems](particles.md)).

OutputOnly node fields, such as a pick sensor's `pickedGeometry`, are not walked: the nodes they report are placed elsewhere.

### Lazy pick index

`PickSystem` owns an index of geometry-bearing placements — one per PATH, so a DEF/USE node keeps a distinct entry and world AABB for each placement — and runs `narrowPhase` on those whose box the ray meets. A `BoxTree` over the boxes finds them, so a pick's cost follows what is near the ray and not the number of objects in the scene. The index is built lazily on the first pick and thereafter:

- re-enumerated only when `TransformSystem::structureRevision()` changes (a hierarchy re-index), `children` or `layers` is written (which can reorder them), a node leaves the scene, a tick throws, or the caller passes a different `maxVisits` budget;
- refit from `TransformSystem::cachedLocal()` when the transform revision changes. Within one refit, consecutive placements reuse accumulated world matrices up to their last common ancestor. A shared node below different parents still gets a separate world matrix for each path. Only the placements under a transform in `TransformSystem::movedNodes()` or with a box in `BoundsSystem::changedBounds()` are refit; if either log no longer reaches back to the last pick, every placement is. The refit selects the two extreme corners for each output axis by coefficient sign and falls back to checking all eight corners for non-finite results.
- When only `BoundsSystem::revision()` changes, the changed boxes are refreshed using the existing world matrices.
- A convex IndexedFaceSet of triangles with a Coordinate and no texCoord is picked without the tessellator. The first pick after a change scans the source faces in blocks of 64 and keeps nothing, so geometry that changes between picks pays for no index. The second pick builds a `PickMesh` that keeps the source points, or one point per corner if that is fewer; a set of 64 triangles or fewer is always scanned. Every other mesh uses the general tessellator.
- Tessellated meshes for the narrow phase are cached per geometry node as a `PickMesh`. A write to a geometry node, or to a node it reads (coordinates, contours, control curves, font style), drops that geometry's mesh and no other. A GeoOrigin write, node removal, a re-enumeration and `markBoundsChanged` on a node that is no geometry source drop them all (`PickSystem::invalidateMeshes()`, called by the context). A bounds change alone keeps them, so moving one object does not re-tessellate the others;
- Geometry nodes with equal content (PROTO instances, Inline copies) share one `PickMesh`, except `Text`, found by the same hash and comparison as the extractor's meshes ([Geometry content identity](extract-deltas.md#geometry-content-identity)). A write gives only the written node its own;
- A `PickMesh` holds a box for every 8 consecutive triangles and a hierarchy of boxes over those, 4 to 1. A ray, or the avatar sweep, tests the triangles whose boxes it reaches. The boxes take one pass to build, in index order, so they suit the output of a tessellator; triangles in random order are nearly all tested;
- Splats, points and line segments come in any order. The first pick of a mesh tests each of them; the second sorts them along a Morton curve and builds `PrimitiveBoxes`, which later picks search nearest box first. Up to 64 are always tested one by one;
- Lines and points have a `BoxTree` of their own, searched with each box grown by the largest pick radius at its distance;
- Each layer, and each node that can give its content another region, has its own pair of trees, so that a pick searches only the regions under the pointer, each with one ray. Regions and ClipPlanes that nothing pickable is in are left out;
- The ClipPlanes in scope are kept by path. A pick works out those of the placements it tests, so `enabled`, `plane` and the transforms above count at once;
- A placement whose box changes leaves the tree and is tested on its own. The tree is built again, over every placement, once those tests have cost about as much as a build. A scene pays per pick for the objects that move, and what they do never slows the search through the ones at rest;
- A Billboard only turns its content about its own origin, so what is under it has a box in the tree that holds a ball around that origin, for every viewer. When the ray meets that box, the pick resolves the world frame from the stored path and the current viewer and tests the exact box. A new camera pose changes the result and no box. That frame has every transform write at once, so `pick()` also refits these boxes for the writes not yet propagated;
- A ParticleSystem has the box of its live particles (`BoundsSystem::particleBounds()`, which ignores `bboxSize`). `invalidateMeshes()`, which the simulation reaches through `markBoundsChanged()`, has the next pick read the boxes of all particle systems again;
- A placement in a [§36 layout frame](layout.md) depends on the camera of its layer and the surface. Its frame is kept with both, so a pick with a still camera works out none. A new camera or surface, or a write to a Layout, LayoutGroup, Layer, Viewport or Billboard, has the next pick work out the frames of the layer again, sharing those of common ancestors. A transform write does so only for what is under it, whether propagated or not;
- A GeoOrigin write enumerates the placements again: geographic frames read it, and no transform log names it;
- Switch and LOD selection is live: each retained path is checked against `whichChoice` and the LOD level selected from the camera in that LOD's local frame. Selection changes take effect without rebuilding the placement index (ADR-0034).

- Passing the live `TransformSystem*` (as `X3DExecutionContext::pick` does)
  enables the cache; a call with `nullptr` rebuilds each time (the old walk's
  result, no cache), so the direct-call API stays correct with no lifetime
  coupling.
- The `WalkBudget`/`budgetExceeded` semantics and the depth/cycle guards are
  preserved: the enumeration spends one visit per node and stops on the same
  doubling-DAG fan-out, returning the same partial best-so-far.
- Placements whose world AABB the ray enters are tested nearest entry first,
  and the search stops once the next box starts beyond the best hit. An
  exact-distance tie still goes to the earliest placement in DFS order, so the
  result equals a full scan's.

### System registration

`PointingSensorSystem` subclasses the `System` base (from `runtime/events/X3DSystem.hpp`). It is registered by the embedder after building the scene graph:

```cpp
ctx.buildSceneGraph(scene);
ctx.addSystem(std::make_shared<PointingSensorSystem>());
```

`attach` is a no-op — sensors are resolved live from the pick path each tick rather than pre-enrolled. No per-node registration is needed. `beforeDetach` covers removal: a removed sensor that is active sends `isActive` FALSE (a drag sensor also applies autoOffset, as on release), and one under the pointer sends `isOver` FALSE.

### Event emission

All field writes go through `ctx.postEvent(node, fieldName, value)`, which enqueues the write into the event cascade so that author `ROUTE`s from outputOnly fields fan out during the cascade drain at tick time. Fields written this way include `isOver`, `isActive`, `touchTime`, `hitPoint_changed`, `hitNormal_changed`, `hitTexCoord_changed`, `trackPoint_changed`, `translation_changed` (Plane), `rotation_changed` (Sphere/Cylinder), and `offset` (autoOffset on deactivation).

### Pure drag-math functions

Each drag header exposes one free function and a result struct; no node or system coupling:

```cpp
// PlaneDrag.hpp
PlaneDragResult planeDrag(const Mat4 &localFrame, const SFRotation &axisRotation,
                          const SFVec3f &p0, const Ray &worldRay,
                          const SFVec3f &offset,
                          const SFVec2f &minPosition, const SFVec2f &maxPosition);

// SphereDrag.hpp
SphereDragResult sphereDrag(const Mat4 &sensorFrame, const SFVec3f &p0Local,
                            const Ray &worldRay, const SFRotation &offset);

// CylinderDrag.hpp
CylinderDragResult cylinderDrag(const Mat4 &localFrame, const SFRotation &axisRotation,
                                const SFVec3f &p0, const SFVec3f &bearingDir,
                                const Ray &worldRay, float diskAngle, float offset,
                                float minAngle, float maxAngle);
```

Inputs and outputs are in the sensor's own frame, `worldOf(sensor)` (its parent group's world matrix), passed as `localFrame` or `sensorFrame`. Plane and Cylinder sensors also take their `axisRotation` A: the tracking surface, the clamp and the angle work in the local sensor coordinate system (the own frame turned by A), and the results are turned back by A, so `trackPoint_changed`, `translation_changed`, `rotation_changed` and `offset` share the frame of a Transform beside the sensor (CS-AXIS-FRAME). The frame and A are frozen at activation and reused for the whole drag (§20.2.2).

Key implementation details:

- PlaneSensor: tracking plane is `z = s0.z` in the local sensor coordinate system, where `s0 = A⁻¹·p0`; the delta from the activation hit plus `A⁻¹·offset` is clamped per-component (`min > max` → unclamped; `min == max` → line sensor locked to that value) and turned back by A. With a 90° `axisRotation` about Z, `minPosition 0 0 maxPosition 2 0` is a vertical slider: a vertical drag reports translation along Y, ready to route into a Transform. §20.4.2 never names the output frame; this is the reading CS-AXIS-FRAME records.
- SphereSensor: virtual sphere of radius `|p0Local|`; relative rotation from `p0_hat` to `p_hat` composed as `q_rel * q_offset` (offset is the base, drag on top).
- A bearing that misses the virtual geometry (parallel to the plane, a plane behind the pointer, off the sphere, outside the cylinder, or a singular sensor frame such as a zero scale) emits nothing: `trackPoint_changed` and the value output keep their last valid values, and autoOffset stores that value on release. §20.4 leaves the miss to the browser.
- CylinderSensor: mode (disk vs cylinder) decided once at activation from the acute angle between the activation bearing direction and the sensor axis (A·Y) versus `diskAngle`; disk mode uses the plane normal to the axis through the activation hit (CS-DISK-PLANE), so the first movement turns the disk by the movement, wherever the press is; cylinder mode uses the infinite cylinder `x² + z² = r²` about the axis; the angle is the right-handed rotation about the axis from the activation point to the current one (a drag from +Z toward +X is positive about +Y); angle clamped between `minAngle` and `maxAngle` when `minAngle <= maxAngle`. `rotation_changed` turns about A·Y.

On a degenerate intersection (bearing parallel to plane, plane behind the pointer, missed sphere/cylinder, singular sensor frame) each function returns a `valid=false` result holding the last valid value, and the system sends no event for it.

### Sensor resolution algorithm

Resolution follows §20.2.1: `resolve()` walks the hit path upward and returns all enabled sensor siblings at the deepest group that has any. An Inline is the parent of its scene's root nodes. Root nodes outside a LayerSet are siblings as the content of layer 0 (§35.4.2), so a sensor directly under `<Scene>` senses the other root nodes but nothing in a Layer. These tied sensors receive independent hover, activation, drag, and release events.

A sensor is considered enabled via `X3DSensorNode::getEnabled()`. A disabled sensor is skipped; the walk continues upward to find the next candidates. A grabbed sensor disabled mid-drag deactivates on the next tick even without pointer motion; other tied sensors continue their grab.

## Anchor activation (§9.4.1)

- `runtime/events/AnchorSystem.hpp` makes an Anchor's children
  pointer-sensitive.
- `attachInteraction` registers it after `PointingSensorSystem` and before
  navigation.
- A click (press and release over the same Anchor's geometry, the innermost
  Anchor on the pick path) activates it, unless a pointing-device sensor in a
  group below it grabbed the pointer that tick. A sensor directly in the Anchor
  does not prevent it: the Anchor is the parent group of both, so they are tied
  and both activate (§20.2.1). While the press is held the Anchor owns the
  pointer, so navigation does not also drag or LOOKAT.
- The url list is tried in order: `"#Name"` binds the viewpoint DEF'd `Name`
  (`set_bind` TRUE); any other url is passed with the `parameter` list to the
  embedder's `AnchorSystem::setAnchorActivationHandler` callback, which loads
  a replacement world or opens a window (cases b/c).
- A `RuntimeSession` host installs it through
  `SessionOptions::anchorActivationHandler`; `attachInteraction` takes the same
  handler as an optional argument.
- `setAnchorCandidateHandler` (`SessionOptions::anchorCandidateHandler`) offers
  the external urls one at a time instead and takes precedence; see
  [Anchor activation](../runtime-session.md#anchor-activation).
- With no handler, a non-fragment url does nothing: the runtime is headless.

## Related

- [Architecture overview](../../explanation/architecture.md)
- [Sensors overview](sensors.md)
- [Key-device sensors](system-keydevice.md)
- [Dirty-bounds-transform](dirty-bounds-transform.md)
- [Execution context](execution-context.md)
- [Event cascade](event-cascade.md)

- §20.2.1 — sensor activation, grab exclusivity, lowest-sensor resolution
- §20.2.2 — drag-sensor common protocol: tracking geometry, `autoOffset`, `trackPoint_changed`
- §20.2.3 — nearest geometry determines which sensor resolves on a pick
- §20.4.1 — CylinderSensor: `diskAngle`, disk/cylinder mode, angle output
- §20.4.2 — PlaneSensor: tracking plane, translation output, min/max clamp
- §20.4.3 — SphereSensor: virtual sphere, rotation output, offset composition
- §20.4.4 — TouchSensor: `isOver`, `isActive`, `touchTime`, hit outputs (point/normal/texCoord), no events on still pointer
- §13 — texture-coordinate parameterization for analytic primitives (Sphere §13.3.7, Box §13.3.1, Cone §13.3.2, Cylinder §13.3.3)
