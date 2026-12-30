---
title: Event cascade
summary: Per-tick event propagation engine — route-loop deduplication and timestamp quantum enforcement.
tags: [subsystem, event-cascade, routes, tick, dedup]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - routes.md
  - execution-context.md
---

# Event cascade

The event cascade engine propagates field events along the ROUTE graph within a
single logical timestamp. It owns breadth-first delivery, per-ROUTE guards,
scoped generated-output admission, field-alias normalization, and the quiescence
signal used by the tick re-evaluation loop.

Hosts reach it through the execution context: post and listen with the calls in
[Event injection and direct writes](execution-context.md#event-injection-and-direct-writes)
and [Field-write listeners](execution-context.md#field-write-listeners). The
place of the cascade in a tick is in
[What one tick does](execution-context.md#what-one-tick-does).

## Purpose and supported scope

[ISO/IEC 19775-1:2023 §4.4.8.3](https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/concepts.html#ExecutionModel)
limits each output field and each ROUTE to one event per timestamp. It does
not limit an inputOnly field to one incoming occurrence. Distinct fan-in ROUTEs
and repeated external inputOnly events, including equal values, must remain
separate handler deliveries.

- `postOutputEvent` is the explicit generated-output path.
- It validates a writable outputOnly endpoint against the context's effective
  field table, then queues without changing storage.
- When drained, the first admitted output wins; subsequent values for that
  field in the same cascade are dropped before the reflection setter,
  observer, or ROUTEs see them.
- The selected value therefore agrees with readback and every routed copy.
- For a Script, ISO/IEC 19777-1 §4.3.5.3 asks for the first event. For the other
  nodes first-admitted is this implementation's policy, not a uniquely mandated
  ISO selection among simultaneous events.
- `EventCascade::addUnsentListener` registers a call for each event of an
  author-declared field that is not sent: a dropped outputOnly value, and an
  inputOutput value that is stored when the field's ROUTEs have already fired.
  `ScriptSystem` reports them in the
  [Script's log](system-script.md#outputs-that-are-not-sent).
- The single-value and multi-value template families in
  `InterpolatorSystem.hpp`, plus the Spline/Squad/Ease, NURBS and GeoPosition
  systems, use this admission rule.
- The six outputOnly Event Utilities types also use it, covering eight fields
  and both IntegerTrigger producer paths; BooleanToggle remains excluded.
- Attach-time first-key readback remains initialization without a posted
  event.
- Producers must not call a node emitter or write its backing field before
  calling `postOutputEvent`.

`postEvent` still supports external ingress and legacy System producers. It
preserves every direct seed occurrence and retains the old cap for routed
non-inputOnly destinations. Legacy output producers are not covered by the
output guarantee. See the [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml) for conformance status.

## Animation delivery

Each time-dependent system queues simultaneous outputs in attachment order, with parsed nodes in document order, Inline content in mount order and later attachments last.

For a batch of [Inline mounts](inline-expand.md#expansion-mechanics), all
arriving nodes have membership and spatial indexes before system attachment
begins. Each node visits eligible systems in registration order. A reload
appends new handlers after surviving handlers. A departing bound node keeps
its outgoing ROUTEs until its unbind events drain.

The FIFO carries `SFTime`, `SFFloat`, `SFVec2f`, `SFVec3f`, `SFRotation` and
`SFColor` inline for these generated fields. Each row describes individual
deliveries in the same cascade.

| Node | Fields | Effect |
|---|---|---|
| TimeSensor | `elapsedTime`, `time`, `fraction_changed` | Queue separate seeds in that order |
| Position, Position2D, Orientation, Scalar and Color interpolators; SplinePosition, SplinePosition2D, SplineScalar and SquadOrientation interpolators | `set_fraction` | Invoke the currently installed input handler |
| The same interpolators | `value_changed` | Admit the generated output before updating readback |
| EaseInEaseOut | `set_fraction`, `modifiedFraction_changed` | The same two effects |
| Transform, HAnimJoint | `translation`, `rotation`, `scale`, `center`, `scaleOrientation` | Write the field and mark the local transform dirty |
| Material | `diffuseColor`, `emissiveColor`, `specularColor`, `ambientIntensity`, `shininess`, `transparency` | Write the field and mark it dirty |
| PhysicalMaterial | `baseColor`, `emissiveColor`, `metallic`, `roughness`, `transparency` | Write the field and mark it dirty |
| UnlitMaterial | `emissiveColor`, `transparency` | Write the field and mark it dirty |
| TextureTransform | `translation`, `rotation`, `scale`, `center` | Write the field and mark it dirty |

`prepareAnimationWrite` holds this list. Every other field takes the reflected
path, including the list outputs of CoordinateInterpolator,
CoordinateInterpolator2D and NormalInterpolator, the NURBS and geospatial
interpolators, and the followers.

The first delivery resolves the field and binds its ordered destinations.
Instances of the same concrete generated type share the field descriptor
and dirty flags for each canonical field name. Each endpoint keeps its own
production stamp and graph revision. Both delivery paths store up to two
edge indexes inline and use a shared snapshot for longer lists. Each index
identifies a destination and the stamp for that source-destination pair.

The first arrival in a later timestamp can use typed delivery while the
graph revision, concrete node type and value type match. Repeated arrivals,
larger fan-outs, extension or author fields, and deliveries with taps or
applicable general input filters use the reflected path. The timing filter
applies only to `startTime` and `stopTime`.

Both paths check node lifetime and static membership, share production and
edge stamps, and snapshot destinations before calling handlers. Each
destination checks eligibility when it reaches the front of the queue, so a
source can feed a Script and a built-in input in the same fan-out.

Listeners:

- Typed delivery checks for them again after a handler or listener runs. An
  endpoint remembers a failed node-listener lookup until the next registration.
- Global listeners, field observers and PROTO outputs still take the
  notification path. Listeners and PROTO interface forwarding receive the
  admitted value through it, and field listeners see the dirty flags.

Two shortcuts save work:

- Consecutive plain setters on one node with the same dirty bits reuse one mark
  until a handler or listener runs.
- When a generated animation field takes the reflected path, its unchanged
  inline value still travels to every destination.

See [ADR-0114](../../explanation/decisions/0114-typed-animation-delivery.md).

## inputOnly fields beside an initializeOnly field

18 geometry inputs are an inputOnly `set_xxx` declared beside an initializeOnly
`xxx` of the same type: Extrusion `set_crossSection`, `set_orientation`,
`set_scale`, `set_spine`; ElevationGrid and GeoElevationGrid `set_height`;
IndexedFaceSet and IndexedLineSet `set_colorIndex`, `set_coordIndex`,
IndexedFaceSet `set_normalIndex`, `set_texCoordIndex`; the `set_index` of the
four indexed triangle and quad sets; PolylineEmitter and VolumeEmitter
`set_coordIndex`. Delivery of such an event writes the value to `xxx` and
reports `xxx` to the field observer, so the mesh is rebuilt
(`replaceInitialValue`). A host `writeField` to `set_xxx` does the same.

## Key files

| File | Role |
|---|---|
| `runtime/events/X3DEventCascadeDecl.hpp` | Declares `EventCascade` and the state that `X3DExecutionContext` stores by value. |
| `runtime/events/X3DEventCascade.hpp` | Defines the retained-input and clock-sampling templates. |
| `runtime/events/X3DEventCascade.cpp` | Implements the breadth-first delivery loop, field and ROUTE guards, alias resolution and observer dispatch. |
| `runtime/events/execution_context/X3DEventCascadeDetail.hpp` | Defines the private endpoint and dispatch records shared by event posting and the two delivery loops. |
| `runtime/events/X3DEventGraph.hpp` | `EventGraph` — the ROUTE table (source `FieldAddress` → ordered sink list); `resolveFieldAlias` free function |
| `runtime/events/X3DFieldAddress.hpp` | `FieldAddress` — `(X3DNode*, std::string field)` pair with equality and `std::hash` |
| `runtime/events/X3DExecutionContext.hpp` | Declares `X3DExecutionContext`, which owns the graph and cascade, and defines the templates for guarding callbacks, finding systems and registering scripts. |
| `runtime/events/execution_context/X3DExecutionContextDetail.hpp` | Defines the context's private `State`, including the scene systems and layer index, and the `InitialTree` shared by scene capture and Inline mounting. |
| `runtime/events/execution_context/AnimationFields.hpp`, `.cpp` | Lists the generated fields with a direct writer for typed animation delivery. |
| `runtime/events/execution_context/HostViews.hpp`, `.cpp` | `HostViews` owns the indexed views from `setViews`, with their eyes and projections, and the forced LOD levels of the tracked viewer and of each view. |
| `runtime/events/execution_context/FieldListeners.hpp`, `.cpp` | `FieldListeners` owns the field-write, node, field and detach listeners, and the snapshot that lets a callback add or remove them during a dispatch. |
| `runtime/events/execution_context/ProtoInterfaces.hpp`, `.cpp` | `ProtoInterfaces` owns the index of IS-connected interface fields and the newest event of each output that a PROTO body supplies. |
| `runtime/events/execution_context/ParentIndex.hpp` | `ParentIndex` owns the scene nodes that name each node, which child edits use to find what a removal leaves unreachable. |
| `runtime/events/execution_context/ViewpointFrame.hpp` | `ViewpointFrame` owns the memoized parent frame of the bound viewpoint and the transforms that invalidate it. |
| `runtime/events/X3DExecutionContext.cpp` | Builds the scene indexes and connects bindable nodes to the cascade. |
| `runtime/events/X3DExecutionContextCascade.cpp` | Drives `tick()`, drains the cascade and delivers typed animation events. |
| `runtime/events/X3DExecutionContextFieldWrites.cpp` | Checks and posts field values, installs the write observer and tracks dirty nodes. Defines `EventCascade::normalizeEnumList` and `EventCascade::normalizedEnumInput` so the cascade header can omit the field codec. |
| `runtime/events/X3DExecutionContextRoutes.cpp` | Resolves ROUTE endpoints, PROTO fields and observed fields, and reports each write to the listeners. |
| `runtime/events/X3DExecutionContextNodes.cpp` | Attaches and detaches nodes as scene membership changes. |
| `runtime/events/SceneFragment.hpp`, `.cpp` | `adoptFragment` joins nodes made at run time (session edits, Script text, PROTO instances) to the scene's author fields, ROUTEs and PROTO interfaces; `joinProtoPeers` starts a PROTO body's other nodes once their instance is in the scene. |
| `runtime/events/AuthoredScene.hpp`, `.cpp` | `AuthoredScene` reads the running scene in its author's terms: tree, places, ROUTEs, and which parents changed since a revision |
| `runtime/events/LiveDocument.hpp`, `.cpp` | `LiveDocument` makes an `X3DDocument` of the running scene for `RuntimeSession::writeScene` |
| `runtime/events/SceneStage.hpp`, `.cpp` | `SceneStage` holds the node-list writes of several edits (`RuntimeSession::editScene`). The scene checks each write as it is made; `commit()` attaches, detaches and reports them together, and a stage that is dropped puts the lists back. |
| `runtime/events/X3DExecutionContextInline.cpp` | Updates the scene indexes when Inline subtrees load or unload and follows the bounds index to recover each edited site’s unique placement path. |
| `runtime/events/X3DExecutionContextSpatial.cpp` | Supplies pointer and keyboard state, transforms, bounds and picking to scene systems. |
| `runtime/events/X3DExecutionContextViewpoints.cpp` | Tracks viewpoint transitions and computes camera poses and projections. |

## Interfaces and seams

### Exposed interface

```cpp
// X3DFieldAddress.hpp — event endpoint
struct FieldAddress {
  X3DNode *node = nullptr;    // raw observer pointer; scene graph owns lifetime
  std::string field;           // canonical X3D field name (alias-normalized)
  bool operator==(const FieldAddress &) const;
};

// X3DEventGraph.hpp — ROUTE table
class EventGraph {
  void addRoute(const FieldAddress &from, const FieldAddress &to);
  void removeRoute(const FieldAddress &from, const FieldAddress &to);
  const std::vector<FieldAddress> &sinks(const FieldAddress &from) const;
  std::size_t routeCount() const;
  void clear();
};

// Also in X3DEventGraph.hpp — field-alias resolution
std::string resolveFieldAlias(const FieldTable &fields, const std::string &name);
std::string resolveFieldAlias(const X3DNode *node, const std::string &name);
// Resolves set_xxx / xxx_changed aliases to the base inputOutput field name.

// X3DEventCascadeDecl.hpp — resolve generated fields before author fields
std::string resolveFieldAlias(const X3DNode *node, const DynamicFieldStore &store,
                              const std::string &name);

// X3DEventCascadeDecl.hpp — cascade engine
class EventCascade {
  explicit EventCascade(const EventGraph &graph);

  // External input or legacy seed: preserve all accepted occurrences.
  // Returns false if a generated enum field rejects a token string.
  bool postEvent(X3DNode *node, const std::string &field, std::any value);

  // Generated outputOnly: enqueue without mutation; admit once before delivery.
  // Throws invalid_argument for unknown/unwritable/non-outputOnly endpoints.
  void postOutputEvent(X3DNode *node, const std::string &field, std::any value);

  // Open a new timestamp for the per-route and per-field stamps.
  void beginTimestamp();

  // Drain pending events to quiescence.
  // freshTimestamp=true (default): begins a timestamp for an outermost drain.
  // Nested drains always retain the active timestamp, including on exceptions.
  // freshTimestamp=false: continues the current timestamp (tick re-eval loop).
  // Returns count of first-time field productions this call; 0 signals quiescence.
  std::size_t process(bool freshTimestamp = true);

  // Register a callback invoked after each successful field delivery.
  void setFieldObserver(std::function<void(const FieldAddress &)>);

  // Register a read-only callback for every admitted delivery, in order.
  using DeliveryTap =
      std::function<void(const FieldAddress &, const std::any &, bool first)>;
  void addDeliveryTap(DeliveryTap);
};
```

### Seam points

- Field delivery via reflection — `EventCascade::deliver` (private) walks `node->fields()` and calls `info.set(*node, value)` for the matching entry.
    - Generated enum token strings travel through ROUTEs as strings. Each
      generated enum field checks its own choice table and applies accepted
      tokens through `setEnumString`. The X3D 4.0 spelling of a token
      (`SPHERE-LOCAL`) is accepted and sent on in the current one.
    - Any node with a reflection table (`X3DNode::fields()`) is automatically deliverable; no cascade-specific registration is needed.
    - When the static table has no match, `deliver` falls back to the node's author fields in its explicitly supplied `DynamicFieldStore` (`authorFields()`) and writes through their synthesized `set` thunk.
    - `buildRoutes` resolves Script and ComposedShader `<field>` sinks through `findEffectiveField()` in `runtime/DynamicField.cpp`. Delivery consults the same store (see finding `SCRIPT-EVENTIN`).
    - An outputOnly author field has no setter: the script engine stores the value before posting it, so `deliver` only calls the field observer, which is how `observe` listeners hear Script outputs.

- Field observer — The cascade calls one observer after each successful
  delivery. `X3DExecutionContext` installs its field-write observer on
  construction to classify dirtiness and notify field-write listeners.
  The `x3d sim` field tracer reads values through
  [snapshot-diff](../../explanation/decisions/0009-sim-snapshot-diff.md).

- Delivery tap — `addDeliveryTap` (also on `X3DExecutionContext`) appends a
  callback the cascade calls for each admitted delivery, before the value
  reaches the field. `first` is false when the field already received a value
  in the timestamp. Taps must not post events or edit ROUTEs. The
  [scene suite](../scene-suite.md) builds its event log from one
  ([ADR-0096](../../explanation/decisions/0096-scene-suite-spec-assertions.md)).

- Input filter — `X3DTimeDependentSystem` registers a shared filter for its
  attached nodes. The cascade checks it before recording a field production,
  writing the field, or forwarding ROUTEs. An active time-dependent node ignores
  `startTime` and `stopTime <= startTime` inputs (§8.2.4.3); direct runtime field
  writes use the same filter. The ordered stop-then-start restart is allowed.

- Timestamp lifecycle owned by execution context — `X3DExecutionContext::tick`
  calls `cascade_.beginTimestamp()` once, then loops
  `cascade_.process(false)` (continuing the same timestamp) after each System
  pass until the return value reaches zero. This implements ISO 19775-1 §4.4.8.3
  step 4. The systems and cascade run repeatedly within one tick. Production
  stamps and the generated-output cap persist across these drains. Reaching a
  new field determines whether another System pass is required.

- Dynamic route mutation during a cascade — `EventCascade::process` snapshots
  the sink list before invoking a handler. A call to `ctx.addRoute` or
  `ctx.removeRoute` (SAI §4.3.7) leaves that snapshot intact. Later deliveries
  bind against the updated graph and retain the current timestamp's guards.

- Script eventsProcessed hook — `X3DExecutionContext::addPostCascadeHook`
  installs a callback run _after_ the cascade drains each tick. `ScriptSystem`
  uses this for the §29.2.4 `eventsProcessed()` phase; that hook may post and
  drain further events. A `process()` call inside `tick()` continues that tick's
  guards, including this post-cascade phase. Nested `process()` calls outside a
  tick also preserve the enclosing cascade; an exception-safe depth guard allows
  only a subsequent outermost fresh call to start another cascade.

## Limitations

- Each standalone `process()` and each `tick(now)` opens a fresh logical
  timestamp; repeated numeric `now` values are not reconciled into one ISO
  timestamp, so outputs and ROUTEs can fire again at the same numeric time.
- `X3DTimeDependentSystem::emit`, used by `TimeSensorSystem`, posts plain
  events rather than `postOutputEvent`. Activation followed by completion in one
  update may queue both `isActive=true` and `isActive=false`.

## Conformance

See the [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml) for conformance status.

## Related

- [Architecture](../../explanation/architecture.md)
- [ROUTEs](routes.md)
- [Execution context](execution-context.md)
- [ADR-0009: sim snapshot-diff](../../explanation/decisions/0009-sim-snapshot-diff.md)
