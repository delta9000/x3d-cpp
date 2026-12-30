---
title: Execution context
summary: The object that runs a scene. Input, field writes, events, the tick, and what to read afterwards.
tags: [subsystem, execution-context, tick, runtime, events]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - event-cascade.md
  - routes.md
  - dirty-bounds-transform.md
  - sensors.md
  - system-script.md
---

# Execution context

`X3DExecutionContext` runs a scene. It holds the ROUTEs, the event cascade,
the behavior Systems, the binding stacks, and the transforms and bounds. A
host sets inputs on it, calls `tick(now)`, and reads the results.
`RuntimeSession` builds one; reach it with `session->context()`.

Watch a field, write one, and send an event. The code is the part `fields` of
`include/x3d/tests/sdk_reference_examples_test.cpp`:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:fields"
```

## What one tick does

`tick(now)` runs these steps in order:

1. Check that `now` is finite and that a [retained batch](#retained-batch-ingress)
   is valid. A failure throws `std::invalid_argument`, and `tickGeneration()`
   does not advance.
2. Take the changes written since the last tick, and open one timestamp.
3. Call `System::beginTick`, then store and announce the retained batch.
4. Let Scripts run `prepareEvents` (§29.2.5), and bring running clocks up to
   `now`. Then deliver the events posted between ticks (§8.2.3).
5. Call every `System::update` and drain the cascade. Repeat until a pass
   produces nothing new (§4.4.8.3 step 4).
6. Call every `System::endTick`, where followers compute their output. If that
   sends events, drain them and repeat step 5.
7. Run the post-cascade hooks: particles, physics, then Script
   `eventsProcessed` (§29.2.4). Events they post are delivered in the same tick.
8. Propagate transforms, then bounds.

- Every step shares one timestamp, so each output field and each ROUTE sends at
  most once per tick (see [Event cascade](event-cascade.md)). A TimeSensor sends
  `time`, `fraction_changed` and `elapsedTime` once, and a sensor that a ROUTE
  starts during the cascade still activates in the same tick.
- Calling `tick()` from inside a tick does nothing. Use `process()` to deliver
  events there.
- A button press and release between two ticks take one tick each, oldest first.

## Behavior

- Runtime entry converts explicitly authored fields with known dimensions from
  the document's UNITs once, before scene systems read them. `buildSceneGraph`,
  `buildFrom` and `refreshSceneTopology` share the marks, so repeated setup does
  not convert twice. Built-in defaults stay canonical.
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
  its first fraction. An event posted between ticks arrives after running
  clocks have advanced to `now`.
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

Removal is not deletion (§4.4.3). When a graph edit makes a subtree unreachable from the scene
roots, its nodes detach in this order:

1. Every system's `beforeDetach` runs, and the events it posts drain in that timestamp through the
   nodes' ROUTEs (§22.4.3: an active sensor reports isActive FALSE).
2. Their pending deliveries are dropped.
3. Their systems detach.

| A removed node | |
|---|---|
| Its ROUTEs | Stay while something still owns it, and reinserting it reconnects them. They go when it is destroyed, or when `detachNodes` is called for deletion (Inline retirement) |
| Events posted to it | Refused (`DetachedNode`) while it is alive. Once it is destroyed, a new node at its address accepts events and ROUTEs and inherits none of the old ones |
| Bookkeeping | Each tick and structural edit forgets destroyed removed nodes while fewer than 64 are kept. Past that, the scan runs once their number has doubled since the last one, so many retained nodes do not slow every edit |

Edits made while others run:

- A node-field write made while the removal events drain (in a `beforeDetach` handler, or a ROUTE it
  fires) does not re-enter the walk. It triggers another pass after the current one, which reports
  only the nodes that newly left.
- A graph edit made in a system's `attach` or `detach` waits until every node of the running edit, or
  of the Inline that loads or unloads, has joined or left. A system so sees one `attach` and one
  `detach` for each stay of a node in the scene.

Reachability and ownership:

- A node-field write recomputes reachability only when it can change it: a
  write to a node outside the scene changes nothing, and a write that keeps
  every node it replaced among the node's children attaches just the new
  subtrees. Any other node-field write walks the scene from its roots.
- A node removed during a tick or a cascade drain is kept alive until its
  systems detach after the drain, even when the edit (such as
  `removeRootNode`) dropped its last owner. So is a new node that such an edit
  removes before its turn to attach: it attaches, then detaches.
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

## Interfaces and seams

### Setup

`RuntimeSession::create` does all of this. A host that builds a context itself
follows [Drive the context and extractor directly](../../how-to/use-the-low-level-api.md).

| Call | Effect |
|---|---|
| `buildSceneGraph(scene)` | Converts units and builds the transform, bounds, binding and pick indexes. Call it after parsing and before the first tick |
| `buildFrom(scene)` | Resolves and registers the scene's DEF-named ROUTEs. The `BridgeResult` lists the rejected ones; see [ROUTEs](routes.md) |
| `buildForSession(scene, worldUrl, budget)` | Both in one walk, with budget checks |
| `addSystem(system)` | Adds a behavior. Systems update in the order they were added |
| `findSystem<T>()` | The first System of type `T`, or null |
| `addScriptSystem(system)` | Adds a ScriptSystem ahead of the others and wires its `eventsProcessed` phase |
| `addPostCascadeHook(hook, phase)` | Runs `hook` once per tick after the cascade settles, in the `Particles`, `Physics` or `Completion` phase |
| `addRoute(from, to)`, `removeRoute(from, to)`, `clearRoutes()` | Edit the live ROUTE table without checks. `RuntimeSession::addRoute` checks direction and type |

### Running

| Call | Effect |
|---|---|
| `tick(now)` | [One tick](#what-one-tick-does). The overloads add phase timings and [retained ingress](#retained-batch-ingress). With a session, call `session->tick` instead: it also reports late Inline loads and texture sizes |
| `process()` | Delivers pending events without advancing the clock |
| `now()`, `tickGeneration()` | The last tick's time, and a counter that moves even when `now` repeats |

### Event injection and direct writes

```cpp
FieldWriteResult
postEvent(X3DNode *node, const std::string &field, std::any value);
FieldWriteResult // keeps a node outside the scene alive until delivery
postEvent(const std::shared_ptr<X3DNode> &node, const std::string &field, std::any value);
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

### PROTO interface fields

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

### Input

Set these between ticks. Systems read them during the next one.

| Call | Input |
|---|---|
| `setPointer(ray)` | World-space ray under the cursor; `sdk::cameraRay` builds one from a pixel |
| `setPointerLayerRays(rays)` | One ray per layer, bottom first, for a scene with a LayerSet. They stay until the next call; with `true` as second argument, until the next `setPointer` |
| `setPointerButton(down)` | Primary button. Each change is queued with the pointer of that moment |
| `setPointerPresent(present)` | Whether the cursor is inside the view. FALSE until the host says otherwise |
| `setPointerScreen(x, y)` | Cursor position from 0 to 1, rightward and upward. Navigation drags read it |
| `borrowPointer(state)` | Puts another pointer in place of the host's in every tick, for a press that does not come from the user. `borrowPointer({})` gives it back |
| `pointerReturning()` | Whether the last tick of a borrowed pointer, in which its button goes up, is still to come. Another press waits for it |
| `setPointerModifiers(bits)` | `sdk::kModifierShift`, `kModifierCtrl` and `kModifierAlt`, for EXPLORE navigation |
| `keys()` | A `KeyState`. `setKey` holds a key down for navigation. `pushCharacter`, `pushActionKey`, `pushModifierKey`, `pushTerminator` and `pushDeletion` send the keystrokes that KeySensor and StringSensor read |
| `setSurface(surface)` | Drawing surface in pixels, and pixels per point; 800 x 600 until set |
| `setHeadPose(position, orientation)` | Head tracking relative to the bound viewpoint. A non-finite component throws `std::invalid_argument` |
| `setViewerWorldPose(matrix)`, `clearViewerWorldPose()` | An absolute rigid camera-to-world pose that overrides the viewpoint. Returns false, changing nothing, for a matrix that is not rigid ([ADR-0065](../../explanation/decisions/0065-absolute-viewer-world-pose.md)) |
| `setViews(views)` | The host's [display views](system-viewdependent.md#multiple-views) |
| `setViewpointOffset(viewpoint, offset)` | The user's navigation offset from a viewpoint (§23.3.1). `navigationViewpoint()` gives the viewpoint to move |

### Results

Read these after a tick.

| Call | Result |
|---|---|
| `worldTransform(node)` | The world matrix. A node that is not a Transform has its nearest Transform ancestor's. A shared (USE) node has the one of its first placement |
| `worldTransformAny(node)` | The same, computed from the current fields instead of the last tick's |
| `worldRotationAny(node)` | The rotations alone along that path, as a background takes them (§24.2.1) |
| `worldTransformUnder(parent, node)` | The world matrix of a shared Transform below one parent |
| `localBounds(node)`, `worldBounds(node)` | Bounding boxes in the node's own frame and in world space |
| `boundViewpoint()`, `boundNavigationInfo()`, `boundBackground()`, `boundFog()` | The bound nodes of the navigation layer, or null. Pass a layer node for another layer |
| `viewMatrix()`, `cameraPose()` | World-to-camera, and its inverse, with navigation and tracking applied |
| `cameraWorldPosition()`, `cameraWorldUp()` | The eye. A head turn leaves the position bit-identical |
| `boundViewpointWorldPose()` | The authored viewpoint alone; identity when none is bound |
| `viewpoints(layer)`, `sceneViewpoints()` | [Every viewpoint](extract.md#camera-data) with its description and camera |
| `pick(ray)` | The closest hit. A cached index makes a pick cost the shapes near the ray, not the whole scene ([lazy pick index](system-pointing.md#lazy-pick-index)). `RuntimeSession::pickAll` returns every hit |
| `dirtyTracker()` | The nodes the last tick changed, with flags |
| `hasPendingFieldChanges()` | Whether writes wait for the next tick |
| `droppedDirtyGeneration()` | The latest earlier tick that ended with changes, or 0 |
| `transformRevision()` | Moves whenever a world matrix or the hierarchy changes |

The bound viewpoint's ancestor frame is cached. It is computed again when
another viewpoint is bound, the scene's structure changes, or a transform on
its path is written.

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

A behavior family implements `System` and registers with `addSystem`. The context calls every
System at these points:

| Member | Runs | Used for |
|---|---|---|
| `attach(X3DNode*, ctx)` | When a node joins the scene | Event-driven systems (interpolators, event utilities) wire inputOnly handlers here and leave `update` a no-op |
| `beginTick(double, ctx)` | Once per tick, before retained ingress and `update`, reading the scene as the previous frame left it | PickSensorSystem (§38.2.2) |
| `update(double, ctx)` | Each tick, before the cascade drains | Time-driven behavior |
| `endTick(double, ctx)` | Once per tick after the `update` passes and the cascade settle, so every input of the timestamp is known. The `update` loop runs again until quiet | DamperSystem and ChaserSystem compute their output (§39.3.1, §39.3.2) |
| `beforeDetach(X3DNode*, ctx)` | Before a node is marked removed | Reports state that the removal ends |

Events posted in `beginTick` and `endTick` join the tick's cascade.

- Event queue — `postEvent` queues input or legacy events. `postOutputEvent` queues generated outputOnly values. The cascade delivers them to registered ROUTEs and wired inputOnly handlers. See [Event Cascade](event-cascade.md).

- `addPostCascadeHook` — `ScriptSystem` installs `runEventsProcessed` here so `Script::eventsProcessed()` fires after the batch cascade drains (ISO 19775-1 §29.2.4). Hooks may post further events, which are drained before `tick()` returns.

- `addChildren` / `removeChildren` edit the MFNode `children` field in delivery order (§10.2.1). Adding skips existing children. Removing skips absent children. A change publishes the final list through `children_changed` in the same cascade.
- A child edit walks only the subtrees that enter or leave the scene. A dropped node stays when a parent outside the dropped subtrees still names it. The first drop indexes every node's parents in one walk, and later child edits keep that index. In a scene with StaticGroup content or [PROTO peer nodes](scene-graph.md) a drop walks the whole scene.
- `classifyDirty` (private) — the cascade's field-delivery observer; maps any delivered `FieldAddress` to dirty flags (`DirtyField`, `DirtyLocalTransform`, `DirtyChildren`, `DirtyBounds`, `DirtyActiveChild`) on the owning node.
    - `writeField` mirrors this classification for direct writes.
    - `DirtyChildren` (a `children`/`addChildren`/`removeChildren` write) is what drives `TransformSystem`'s structural re-walk each tick.
    - A node-valued output that only reports other nodes (such as `CollisionSensor.contacts`) uses `DirtyField`. Reference ownership and the topology revision still advance. The [structure log](extract-deltas.md#structural-deltas) excludes these reports. `GeoLOD.children` places tiles and remains structural.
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

- Host input — Systems read `ctx.pointerState()`, `ctx.keys()` and `ctx.headPose()` inside `update`.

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
server ([ADR-0094](../../explanation/decisions/0094-x3drc-control-protocol.md)),
or keeps a node across ticks.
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

## Key files

| File | Role |
|---|---|
| `runtime/events/X3DExecutionContext.hpp` | Primary type: owns route graph, cascade, System list, post-cascade hooks, and all scene-level subsystem instances; exposes `tick()`, `buildSceneGraph`, `buildFrom`, `postEvent`, `writeField`, and pull surfaces |
| `runtime/events/X3DSceneBridge.hpp` | Free functions that bridge a parsed `Scene`'s DEF-named ROUTEs onto a context (`buildRoutes`), and convenience attach helpers for view-dependent, interpolator, event-utility, and key-device Systems. Declarations only: the definitions are compiled once in `X3DSceneBridge.cpp` (part of `x3d_cpp_runtime`), so including the bridge does not pull in every system header. Include a system's own header to use the object an `attach*` helper returns. |
| `runtime/scene/CallbackLifetime.hpp` | Shared callback revocation state and serial in-flight teardown checks |
| `runtime/events/X3DSystem.hpp` | `System` — the current behavior-family abstraction; `attach(node, ctx)`, `update(now, ctx)`, `beginTick(now, ctx)` and `endTick(now, ctx)` |

## Related

- [Architecture](../../explanation/architecture.md)
- [Event Cascade subsystem](event-cascade.md)
- [Routes subsystem](routes.md)
- [Dirty / Bounds / Transform subsystem](dirty-bounds-transform.md)
- [Sensors subsystem](sensors.md)
- [Script execution](system-script.md)

- ISO 19775-1 §4.4.8.3 (event model, per-tick evaluation order) and §29.2.4 (Script `eventsProcessed` timing) are the normative grounding for the tick loop and post-cascade hook ordering.
