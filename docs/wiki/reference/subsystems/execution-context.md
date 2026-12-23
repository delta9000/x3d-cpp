---
title: Execution context
summary: Per-tick driver, field-write seam, and scene bridge that coordinate the runtime event loop.
tags: [subsystem, execution-context, tick, runtime, events]
updated: 2026-12-23
related:
  - ../../explanation/architecture.md
  - event-cascade.md
  - routes.md
  - dirty-bounds-transform.md
  - sensors.md
  - system-script.md
---

# Execution context

## Purpose

The Execution Context is the object a browser or SDK consumer drives each frame. It aggregates the route graph, the event cascade, the System registry, and all scene-level subsystems (transform hierarchy, bounds, binding stacks, pick, pointer, keyboard, head pose) into a single tick-addressable unit.

## Behavior

- Calling `tick(now)` is the sole entry point into the live event loop: it
  advances the clock, lets every registered System emit time-driven events,
  runs the event cascade to quiescence, fires post-cascade hooks (Script
  `eventsProcessed`), and then propagates dirty state through the transform
  and bounds subsystems.
- The Execution Context is the boundary between parse-time (a `Scene`) and
  runtime (live animated state).
- Runtime entry normalizes explicitly authored fields with known dimensions
  once, before scene systems consume them.
- `buildSceneGraph`, `buildFrom`, and `refreshSceneTopology` share per-scene
  normalized-field marks, so repeated setup and topology refreshes do not
  multiply conversion factors.
- Built-in defaults stay canonical.
- After entry, `writeField`, event payloads and routed updates use initial
  units directly.
- The implementation and field map live in `runtime/UnitConversion.hpp`. The
  map covers every authorable length, angle, mass and force field of the
  built-in nodes. Mixed fields have their own rules: light and
  PointProperties `attenuation` (1/length, 1/length²), `ClipPlane.plane`
  (offset only), `TextureCoordinateGenerator.parameter` in
  SPHERE-REFLECT-LOCAL mode (the eye point), `Layout.offset`/`size`
  (components in WORLD units) and `HAnimMotion.values` (position channels;
  rotation channels are HAnim degrees). Geospatial coordinates follow their
  `geoSystem`, and the bboxSize and damper `tolerance` -1 sentinels are kept.
- Writers convert back to the document's units on output
  ([Codecs writers](codecs-writers.md#unit-output-after-normalization)).

Each tick drops the previous tick's dirty set and incorporates pending
between-tick writes before evaluating Systems. `droppedDirtyGeneration()`
names the latest earlier tick that ended with changes, so a pull consumer can
tell that a tick it never read changed the scene. Transform and bounds
propagation use the resulting dirty set.

`visible` writes are active-traversal changes (`DirtyChildren | DirtyBounds`),
like active-child selection. This lets extraction remove hidden placements and
recover initially hidden branches without depending on existing render items.
Other Shape and scoped ClipPlane/LocalFog descriptor invalidation is handled by
the extractor's [replacement contract](extract-deltas.md#scoped-render-state-replacement-contract).

## Retained batch ingress

- The additive `tick(now, vector<RetainedInput>)` overload installs
  inputOutput storage together after clearing the previous dirty set and
  opening the timestamp.
- It then announces the installed occurrences and drains queued inputs and
  ROUTEs before the first system evaluation.
- This lets a TimeSensor read a newly submitted cycle interval before emitting
  its first fraction.
- Ordinary `tick(now)` retains its existing systems-first ordering.
- Each retained entry contains a canonical `FieldAddress` (no `set_` or
  `_changed` alias) and an owning boxed value.
- The whole batch is checked before anything is stored or the tick advances
  (`EventCascade::checkRetained`). An entry fails when its node is null, its
  field is unknown or not inputOutput, the field has no setter, or the value
  does not hold the field's C++ type. An enum field also takes its X3D token
  string(s), which must all be known. The first failure throws
  `std::invalid_argument` naming its index; storage and `tickGeneration()` are
  unchanged.
- The check is about kind and access only: callers still preflight range,
  context and topology.
- Static inputOutput fields only are accepted; author-declared Script fields
  are outside this seam. An IS-connected inputOutput PROTO interface field,
  named exactly, stages on each of its body fields (see
  [PROTO interface fields](#proto-interface-fields)); its outcome is `Applied`
  when any body field took the value.
- Native input filters can suppress an entry.
- `tick(now, timings, ingress, &outcomes)` reports one `IngressOutcome` per
  entry, in batch order: `Applied` (stored) or `Filtered` (an input filter
  dropped it).
- Installed entries are announced without invoking their setter twice;
  observers read the final retained storage.
- The cascade uses the same output/ROUTE guards throughout ingress and system
  evaluation, with no extra tick.
- A setter that throws after the check can leave earlier entries stored;
  callers must retire or fault that execution.
- `callbacksIdle()` reports whether guarded calls have returned and callbacks
  remain live; it provides no synchronization.

`control_primitives_test.cpp` covers this ordering with the standard runtime: a
TimeSensor's ingress `cycleInterval` governs its first `fraction_changed` in the same tick.

## Host-retained nodes

- A graph edit that makes a subtree unreachable from the scene roots detaches
  its nodes: first every system's `beforeDetach` runs and the events it posts
  drain in that timestamp, through the nodes' ROUTEs (§22.4.3: an active
  sensor reports isActive FALSE); then their pending deliveries are dropped and
  their systems detach. Removal is not deletion (§4.4.3): a removed node keeps
  its ROUTEs while something still owns it, and reinserting it reconnects them.
  Its ROUTEs go when it is destroyed, or when `detachNodes` is called for
  deletion (Inline retirement). Events posted to a removed node that is still
  alive are refused (`DetachedNode`); once it is destroyed, a new node at its
  address accepts events and ROUTEs and inherits none of the old ones. Each
  tick and structural edit forgets destroyed removed nodes while fewer than 64
  are kept; past that, the scan runs once their number has doubled since the
  last scan, so retaining many removed nodes does not slow every structural
  edit.
  A node-field write made while those removal events drain (a `beforeDetach`
  handler, or a ROUTE it fires) does not re-enter the walk: it triggers another
  pass after the current one, which reports only the nodes that newly left.
  A graph edit made in a system's `attach` or `detach` waits too, until every
  node of the running edit, or of the Inline that loads or unloads, has joined
  or left. A system so sees one `attach` and one `detach` for each stay of a
  node in the scene.
- A node-field write recomputes reachability only when it can change it: a
  write to a node outside the scene changes nothing, and a write that keeps
  every node it replaced among the node's children attaches just the new
  subtrees. Any other node-field write walks the scene from its roots.
- A node removed during a tick or a cascade drain is kept alive until its
  systems detach after the drain, even when the edit (such as
  `removeRootNode`) dropped its last owner.
- The context owns every scene node from `buildSceneGraph` (or its later
  attach) until its systems detach it, or until the context is destroyed.
  Systems keep raw node pointers between attach and detach, so those stay
  valid when the last outside owner goes by a path that bypasses
  `writeField`: a direct generated setter, or destroying the `Scene` before
  the context. A node dropped by a direct setter is detached at the next
  edit that walks the scene from its roots.
- `addRoute(from, to, fromOwner, toOwner)` tracks an endpoint outside
  `sceneNodes()` (a node a Script created and has not inserted) through its
  owner: once that node is destroyed, deliveries to it are dropped and its
  ROUTEs go, and a new node at its address inherits none of them.
  `addRoute(from, to)` and null owners leave an outside endpoint's lifetime to
  the caller.
- `retainNodes(nodes)` declares host-owned nodes as extra liveness roots, so
  they keep their fields, ROUTEs and attached systems while unreachable.
- They are not render roots.

## Activation ownership and retirement

Who owns an activated context, how callbacks retire, author-field ownership
and the process-wide diagnostics are in
[Activation ownership](activation-ownership.md).

## Key files

| File | Role |
|---|---|
| `runtime/events/X3DExecutionContext.hpp` | Primary type: owns route graph, cascade, System list, post-cascade hooks, and all scene-level subsystem instances; exposes `tick()`, `buildSceneGraph`, `buildFrom`, `postEvent`, `writeField`, and pull surfaces |
| `runtime/events/X3DSceneBridge.hpp` | Free functions that bridge a parsed `Scene`'s DEF-named ROUTEs onto a context (`buildRoutes`), and convenience attach helpers for view-dependent, interpolator, event-utility, and key-device Systems. Declarations only: the definitions are compiled once in `X3DSceneBridge.cpp` (part of `x3d_cpp_runtime`), so including the bridge does not pull in every system header. Include a system's own header to use the object an `attach*` helper returns. |
| `runtime/scene/CallbackLifetime.hpp` | Shared callback revocation state and serial in-flight teardown checks |
| `runtime/events/X3DSystem.hpp` | `System` — the current behavior-family abstraction; `attach(node, ctx)`, `update(now, ctx)`, `beginTick(now, ctx)` and `endTick(now, ctx)` |

## Interfaces and seams

### Exposed interface (`x3d::runtime::X3DExecutionContext`)

Lifecycle — parse to runtime:

```cpp
// Normalize authored known dimensional fields once, then build the
// scene-graph indices (transforms, bounds, bindings, pick).
// Must be called after parsing, before tick().
void buildSceneGraph(Scene &scene);

// Normalize any not-yet-normalized fields, then resolve and register the
// parsed Scene's DEF-named ROUTEs. Already normalized fields are skipped.
// Thin wrapper over buildRoutes() from X3DSceneBridge.hpp.
BridgeResult buildFrom(Scene &scene);
// Both in one walk, with budget checks; RuntimeSession::create builds this way:
SessionBuild buildForSession(Scene &scene, std::string_view worldUrl, const Budget &budget);
```

Per-frame driver:

```cpp
// Advance to time `now` (seconds). Calls every System::beginTick (before any
// retained ingress), then every System::update, drains the
// cascade to quiescence (ISO 19775-1 §4.4.8.3 step 4 repeated-pass loop),
// calls every System::endTick once and drains again until quiet,
// fires post-cascade hooks, then propagates dirty transforms (local TRS changes
// AND DirtyChildren structural re-index) and bounds.
void tick(double now);

// Drain pending events without advancing the clock.
void process();

double now() const;
```

Route management:

```cpp
void addRoute(const FieldAddress &from, const FieldAddress &to);
void removeRoute(const FieldAddress &from, const FieldAddress &to);   // SAI §4.3.7
void clearRoutes();
```

System registration:

```cpp
void addSystem(std::shared_ptr<System> system);

// Convenience: inserts ScriptSystem first (prepareEvents before sensors)
// and wires its post-cascade eventsProcessed phase.
template <class ScriptSystemT>
void addScriptSystem(std::shared_ptr<ScriptSystemT> sys);

// Registers a hook run after the cascade drains each tick (ISO §29.2.4).
void addPostCascadeHook(std::function<void(X3DExecutionContext &)> hook);

```

#### Event injection and direct writes

```cpp
FieldWriteResult
postEvent(X3DNode *node, const std::string &field, std::any value);
void postOutputEvent(X3DNode *node, const std::string &field, std::any value);
[[nodiscard]] FieldWriteResult
writeField(X3DNode *node, const std::string &field, std::any value);

enum class FieldWriteResult {
    Ok, NullNode, DetachedNode, UnknownField, NotWritable, TypeMismatch, Filtered
};
```

`writeField` resolves generated and author fields through the context's owner.
It accepts the `set_` and `_changed` aliases of inputOutput fields. A
successful write applies immediately, classifies dirtiness and notifies
field-write listeners.

| Result | Meaning |
|---|---|
| `Ok` | The field was written |
| `NullNode` | The node pointer is null |
| `DetachedNode` | The node was detached from the context |
| `UnknownField` | The node has no matching field |
| `NotWritable` | The field is outputOnly or has no write path |
| `TypeMismatch` | The value has the wrong type or an invalid enum token |
| `Filtered` | An input filter rejected the value |

Both `writeField` and `postEvent` accept generated enum values as
`std::string`. Use one token for SFEnum or a whitespace- or comma-delimited
list for MFEnum. An invalid token returns `TypeMismatch`. `postEvent` checks
the field and the value before queueing: an unknown field is `UnknownField`,
and a value that does not hold the field's C++ type (an `SFFloat` for an
`SFVec3f` field, a `double` for an `SFFloat`) or an invalid enum token is
`TypeMismatch`. For `postEvent`, `Ok` means the event entered the queue. The
cascade applies input filters and notifies field-write listeners when it
delivers an accepted event.

#### PROTO interface fields

The primary node of an expanded PROTO instance stands for the instance. When
the host names a field that the primary node does not have itself, the context
looks for an IS-connected interface field of that instance, in the built scene
or in the retained scene of an Inline that holds it (IMPORTed instances).
`protoInterfaceField(node, field, asSource)` returns that field's declared
name, type, access and IS-connected body fields.

| Call | On an IS-connected interface field |
|---|---|
| `writeField` | Writes every body field; outputOnly is `NotWritable` |
| `postEvent` | Checks the value against the interface type, then queues it at every body field |
| `fieldType` | The declared interface type (`set_x`/`x_changed` aliases included) |
| `observe` | Observes the first body field; the `FieldEvent` names that body node and field |
| retained ingress | An inputOutput field named exactly stages on every body field |

An interface field with no IS connection keeps its own storage on the primary
node and is reached as an author field. A field the primary node has itself
always wins over an interface field of the same name.

Input seams (consumer-to-runtime, between ticks):

```cpp
// Pointer / pointing-device sensor input:
void setPointer(const Ray &worldRay);
void setPointerButton(bool down);
void setPointerPresent(bool present);
const PointerState &pointerState() const;

// Keyboard input:
KeyState &keys();             // setKey, pushCharacter, pushActionKey, pushModifierKey,
const KeyState &keys() const; // pushTerminator, pushDeletion

// Absolute camera override (rigid camera-to-world; see ADR-0065):
bool setViewerWorldPose(const Mat4 &cameraToWorld); // false: rejected, pose unchanged
void clearViewerWorldPose();

// Relative head tracking (every component finite, else invalid_argument):
void setHeadPose(const SFVec3f &pos, const SFRotation &ori);
const HeadPose &headPose() const;

// Per-viewpoint user navigation offset (§23.3.1):
const ViewpointOffset &viewpointOffset(X3DNode *vp) const;
void setViewpointOffset(X3DNode *vp, const ViewpointOffset &off);

// The bound viewpoint, or the layer's default one outside the scene:
X3DNode *navigationViewpoint();
```

Pull surfaces (read after tick):

```cpp
const DirtyTracker &dirtyTracker() const;
bool hasPendingFieldChanges() const;      // field dirtiness awaiting a tick
std::uint64_t droppedDirtyGeneration() const; // latest generation before the current one whose tick ended with changes (0 if none)
Mat4  worldTransform(const X3DNode *n) const;       // first-path world (cached); non-Transform nodes inherit their nearest Transform ancestor
Mat4  worldTransformAny(const X3DNode *n) const;    // any node (Transform = own world; non-Transform = nearest ancestor Transform's world; computed live)
Mat4  worldRotationAny(const X3DNode *n) const;     // the rotations alone along that path
Mat4  worldTransformUnder(const X3DNode *parent, const X3DNode *n) const; // Transform n through one parent edge; DEF/USE node => a world per parent
std::uint64_t transformRevision() const;            // monotonic TransformSystem::revision() — bump per world/index change
Aabb  localBounds(const X3DNode *n) const;
Aabb  worldBounds(const X3DNode *n) const;          // composes localBounds with the ancestor Transform's world (via worldTransformAny)
X3DNode *boundViewpoint() const;
X3DNode *boundNavigationInfo() const;
X3DNode *boundBackground() const;
X3DNode *boundFog() const;
void removeBoundNode(X3DNode *node);
Mat4 boundViewpointWorldPose() const;      // authored world pose; identity if none bound
Mat4 viewMatrix() const;                   // effective world-to-camera; origin base if unbound
Mat4 cameraPose() const;                   // camera-to-world, built directly (viewMatrix() = cameraPose()⁻¹)
SFVec3f cameraWorldPosition() const;       // cameraPose() origin: a head turn leaves it bit-identical
SFVec3f cameraWorldUp() const;
PickResult pick(const Ray &worldRay) const;  // index-backed (see below)
Mat4 worldOf(const X3DNode *node) const;   // parent-group frame of a sensor node
```

`pick()` threads the live viewer pose and the context's `TransformSystem` into an index-backed `pickClosest`: the placement index is rebuilt only when the hierarchy changes, refit when a transform or the `BoundsSystem` revision changes, so a pick costs a broad phase over geometry-bearing placements instead of a whole-graph walk. A placement under a Billboard is resolved for the current viewer when the ray comes near it. See [Lazy pick index](system-pointing.md#lazy-pick-index).

The bound viewpoint's ancestor frame (the first-path `worldOf` walk inside `boundViewpointWorldPose()`, and so `cameraWorldPosition()`/`cameraWorldUp()`) is memoized. It is recomputed when the bound viewpoint changes, the scene topology revision moves, or a transform-bearing ancestor on its path is written.

### Unbound viewer

- Without a bound Viewpoint, `viewMatrix()` composes stored head tracking after
  `defaultViewerPose()`: the Viewpoint default position (0 0 10) looking down
  −Z (§23.4.7).
- With identity tracking that is the camera, the listener used by `Sound` and
  by a `SpatialSound` without a `ListenerPointSource`, and the eye used by LOD
  and GeoLOD.
- `viewerBasePose()` is the camera before head tracking: the bound Viewpoint's
  world pose and navigation offset, or `defaultViewerPose()`.
- `setViewerWorldPose` overrides the whole effective camera.
- `boundViewpoint()` stays null and `boundViewpointWorldPose()` returns
  identity; no node is inserted.
- See [ADR-0106](../../explanation/decisions/0106-unbound-viewer-default-pose.md).

### Seam points

- `System` abstraction — behavior families implement `System::attach(X3DNode*, X3DExecutionContext&)` and `System::update(double, X3DExecutionContext&)`, then register via `addSystem`. The context calls every System's `update` each tick before draining the cascade. `System::beginTick(double, X3DExecutionContext&)` runs once per tick before retained ingress and `update`, reading the scene as the previous frame left it; its events join the tick's cascade. PickSensorSystem uses it (§38.2.2). `System::endTick(double, X3DExecutionContext&)` runs once per tick after the `update` passes and the cascade settle, so every input of the timestamp is known; its events join the tick's cascade and the `update` loop runs again until quiet. DamperSystem and ChaserSystem compute their output there (§39.3.1, §39.3.2). `System::beforeDetach(X3DNode*, X3DExecutionContext&)` reports state that a node's removal ends, before the node is marked removed. Event-driven systems (interpolators, event utilities) do all work in `attach`-wired inputOnly handlers and leave `update` a no-op.

- Event queue — `postEvent` queues input or legacy events. `postOutputEvent` queues generated outputOnly values. The cascade delivers them to registered ROUTEs and wired inputOnly handlers. See [Event Cascade](event-cascade.md).

- `addPostCascadeHook` — `ScriptSystem` installs `runEventsProcessed` here so `Script::eventsProcessed()` fires after the batch cascade drains (ISO 19775-1 §29.2.4). Hooks may post further events, which are drained before `tick()` returns.

- `addChildren` / `removeChildren` edit the MFNode `children` field in delivery order (§10.2.1). Adding skips existing children. Removing skips absent children. A change publishes the final list through `children_changed` in the same cascade.
- A child edit walks only the subtrees that enter or leave the scene. A dropped node stays when a parent outside the dropped subtrees still names it. The first drop indexes every node's parents in one walk, and later child edits keep that index. In a scene with StaticGroup content or [PROTO peer nodes](scene-graph.md) a drop walks the whole scene.
- `classifyDirty` (private) — the cascade's field-delivery observer; maps any delivered `FieldAddress` to dirty flags (`DirtyField`, `DirtyLocalTransform`, `DirtyChildren`, `DirtyBounds`, `DirtyActiveChild`) on the owning node.
    - `writeField` mirrors this classification for direct writes.
    - `DirtyChildren` (a `children`/`addChildren`/`removeChildren` write) is what drives `TransformSystem`'s structural re-walk each tick.
    - `Switch.whichChoice` uses `DirtyActiveChild`, as does computed LOD selection through `markActiveChildChanged`, so the transform and bounds indexes stay in place; a field named `whichChoice` on any other node (a PROTO interface or Script field) stays `DirtyField`.
    - `markContentRefreshed(node)` marks a url node `DirtyField` without a field write when its [autoRefresh](system-asset-io.md#autorefresh) falls due, so the next delta re-reads the materials that use it.
    - A `geoSystem` write on GeoLocation/GeoTransform adds `DirtyLocalTransform`, since it changes the node's local frame.
- `tick(now, TickTimings*)` — optional overload that fills per-phase milliseconds for systems/cascade, post-cascade hooks, transforms, and bounds. The one-argument `tick(now)` reads no clocks.

- `X3DSceneBridge.hpp` free functions — `buildRoutes(Scene&, X3DExecutionContext&)` resolves DEF-named ROUTEs to `FieldAddress` endpoints and calls `ctx.addRoute` after field, direction, and type checks.
    - For expanded PROTOs it consults the declared interface before the primary node's fields, follows `IS` targets on either endpoint, and retains inherited `metadata` through the primary's current storage.
    - Pre-resolved PROTO-body and Inline-internal routes bypass DEF-name lookup but receive the same physical endpoint checks through `findEffectiveField()`, without another PROTO redirect lookup.
    - `BridgeResult` counts added edges; `RouteError::scope` identifies the Scene, PROTO-body, or Inline route collection for its relative `index`.
    - Dangling Scene DEFs are skipped silently.
    - During `RuntimeSession::create`, a tree of generated nodes with implicit units can supply the membership preorder to both spatial indexes, layer zero and system attachment. The route bridge uses the unit marks recorded during capture. A separate call to `buildFrom` checks the current fields again so edits made after `buildSceneGraph` take effect.
    - A flat set of mounted Inlines can participate in the preorder. Shared nodes, PROTO peers, nested mounts, custom fields and nodes that can invoke host measurement or projection callbacks retain the independent attachment walk. It visits rendered roots and non-rendered PROTO peers via `detail::forEachNode`. A topology revision or changed root count during attachment invalidates either list. See [ADR-0115](../../explanation/decisions/0115-session-load.md).
    - `InlineRuntimeSystem` refreshes membership, transforms, bounds and picking once per batch of successful expansions. It enrolls the arriving nodes and adds their routes to the live graph. Shared nodes and earlier child edits do not matter: the indexes follow below the edited Inlines only. The whole scene is walked again when it has PROTO peers, expanded sources, dynamic fields or a UNIT that needs conversion, when a child list changed earlier in the same tick, when a resolver edited a node above the Inline directly, or when a departing node stays in use outside its Inline. The bridge records the node kinds accepted by each filtered standard system for later attachment. Host systems receive every live node.
    - The context records the sites and exact topology revision interval for [scoped Inline deltas](extract-deltas.md#scoped-structural-deltas). A mount batch advances the revision once. Consecutive unloads in one tick each advance it once and contribute the detached node identities.
    - Unconnected PROTO interface fields use Scene-owned entries.

- Consumer input seams — the context owns `PointerState`, `KeyState`, and `HeadPose` structs that the consumer writes between ticks via `setPointer*`, `keys()` and `setHeadPose`. Systems read these via `ctx.pointerState()`, `ctx.keys()`, and `ctx.headPose()` inside `update`.

### Tick loop invariants

`tick(now)` requires a finite `now`: NaN or an infinity throws
`std::invalid_argument` before anything changes, and `tickGeneration()` does
not advance. The `tick(now)` implementation enforces these requirements:

1. Quiescence loop (ISO 19775-1 §4.4.8.3 step 4): Systems are updated and the cascade is drained in a `do { update all systems } while (cascade.process(false) != 0)` loop. A single timestamp and its route/output admission guards span the entire pass set.

2. Systems run again in that loop, so a TimeSensor (and every other
   `X3DTimeDependentSystem` node) sends its continuous outputs (`time`,
   `fraction_changed`, `elapsedTime`) once per tick: observers and ROUTEs see
   one value per tick, while a sensor a ROUTE starts during the cascade still
   activates in the same tick.

3. Reentrancy guard: a `ticking_` flag is an implementation safety decision that causes a recursive `tick()` call (e.g. a System calling `tick()` from `update`) to silently no-op, protecting timestamp and dirty state from clobbering. This guard is not an ISO 19775-1 requirement; it is a defensive implementation choice.

### Field-write listeners

Every listener receives a `FieldEvent` after the write and after dirty classification: `address` (alias-resolved), `node`, `field`, the delivered `value`, the tick `time` and `turn` (`tickGeneration()`), and lazily resolved `info()`, `type()` and `access()` (author fields included). A listener that needs only the address may take `const FieldAddress &`. Writes an input filter dropped are not reported. A listener may post events; they join the current timestamp.

Every registration returns a `ListenerId`; `removeListener(id)` removes exactly that one and returns false when it is already gone, including after its node was detached.

| Call | Hears | Also removed by |
|---|---|---|
| `addFieldWriteListener(l)` | Every write | Nothing else (context lifetime) |
| `addFieldWriteListener(owner, l)` | Every write | `removeFieldWriteListeners(owner)`, or detaching `owner` |
| `addNodeFieldWriteListener(node, l)` | Writes to `node`, found by lookup rather than offered to every listener (ShaderSystem, one per shader node) | `removeFieldWriteListeners(node)`, or detaching `node` |
| `observe(node, field, l)` | Writes to one readable (inputOutput or outputOnly) field of `node`, author fields included, by any path: cascade delivery, ROUTE, staged ingress, `writeField` or a generated output. Aliases resolve to the canonical name; throws `invalid_argument` for a null node or an unknown or unreadable field | Detaching `node` |
| `addNodeDetachListener(fn)` | `fn(node)` once for each node `detachNodes` releases, before its identity is released and its listeners removed | Nothing else |

Systems use the first three for nodes that react to a write themselves: IntegerTrigger re-emitting `triggerValue` (§30.4.6) and key-device focus arbitration (§21.2). A write is offered to the listeners registered before it; one added during a dispatch hears from the next write, and one removed during a dispatch is not called again. Registration and removal are O(1) amortized outside a dispatch.

### Node identity and paths

These serve a host that controls the scene from outside, such as the X3DRC
server ([ADR-0094](../../explanation/decisions/0094-x3drc-control-protocol.md)).
`RuntimeSession` forwards `idOf`, `nodeById`, `pathOf` and `findByPath`.

| Call | Contract |
|---|---|
| `idOf(node)` | A `NodeId` (slot and generation), issued on first use and stable while the node is in `sceneNodes()`; the null id for any other raw pointer. `NodeId` is hashable |
| `idOf(shared_ptr)` | The same for any node the caller holds, such as an expanded Inline's original node; the id also stops resolving when the node is destroyed |
| `nodeById(id)` | The node, or null once it was detached. A released slot is reused with a new generation, so an old id never names another node |
| `sceneNodes()` | Nodes reachable from the roots and retained Inline content as of the last graph build or topology refresh |
| `pathOf(scene, node)` (`runtime/NodePath.hpp`) | A `NodePath` naming the node: the smallest DEF or IMPORT AS name in the root scene, else in a loaded Inline scene (`contexts` holds the Inline DEF names, outermost first), else its first position from the roots (`root`, then `steps` of field name and index). Empty when the node is not reachable |
| `findByPath(scene, path)` | The node a `NodePath` names, or null |
| `formatNodePath(path)`, `parseNodePath(text, error)` | The text form `[context '::']* (name \| /roots/n(/field/n)*)`, names writing `:` `$` `/` `%` `#` `[` `]` as `%XX` (`escapeNodePathName`). X3DRC addresses and `x3d_session_node_path` use it |
## Related

- [Architecture](../../explanation/architecture.md)
- [Event Cascade subsystem](event-cascade.md)
- [Routes subsystem](routes.md)
- [Dirty / Bounds / Transform subsystem](dirty-bounds-transform.md)
- [Sensors subsystem](sensors.md)
- [Script execution](system-script.md)

- ISO 19775-1 §4.4.8.3 (event model, per-tick evaluation order) and §29.2.4 (Script `eventsProcessed` timing) are the normative grounding for the tick loop and post-cascade hook ordering.
