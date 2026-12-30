---
title: RuntimeSession and SessionOptions
summary: Session construction, configuration defaults, tick overloads, accessors, diagnostics and ownership.
tags: [reference, sdk, session, embedding]
updated: 2026-12-30
related:
  - native-host-contract.md
  - subsystems/sdk-facade.md
  - ../how-to/integrate-a-native-host.md
---

# RuntimeSession and SessionOptions

Header: `x3d/session.hpp` or `x3d/sdk.hpp`; namespace: `x3d::sdk`; target: `x3d_cpp::sdk`.
The declarations are in `runtime/extract/RuntimeSession.hpp` and the definitions in `runtime/extract/RuntimeSession.cpp`.

`RuntimeSession` owns a document, execution context and extractor together.
It builds scene indices, resolves ROUTEs and attaches the configured systems
before `create` returns. The host supplies the renderer, thread and event loop.
See [Integrate a native host](../how-to/integrate-a-native-host.md) for the
steps, or the [native host contract](native-host-contract.md) for mutation and
render-feed rules.

The programs on this page are parts of `include/x3d/tests/sdk_reference_examples_test.cpp`, a program that
the tests run. In the Markdown source each is a line that names its part, such as `frame-loop`; the
code stands there between `[start:frame-loop]` and `[end:frame-loop]`.

The whole frame loop, with the `renderer` of
[Reading a frame](subsystems/extract.md#reading-a-frame):

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:frame-loop"
```

## Construction and frame methods

Member signatures of `sdk::RuntimeSession`:

```cpp
static std::unique_ptr<RuntimeSession> create(X3DDocument doc,
                                            SessionOptions options = {});

void tick(double now);
void tick(double now,
          const std::vector<X3DExecutionContext::RetainedInput> &ingress);
void tick(double now, X3DExecutionContext::TickTimings *timings,
          const std::vector<X3DExecutionContext::RetainedInput> &ingress = {});
void tick(double now, X3DExecutionContext::TickTimings *timings,
          const std::vector<X3DExecutionContext::RetainedInput> &ingress,
          std::vector<X3DExecutionContext::IngressOutcome> *outcomes);

bool setViews(std::span<const ViewVolume> views);
bool setViewVolumes(std::span<const Mat4> matrices, std::span<const ViewEye> eyes = {},
                    ClipDepth depth = ClipDepth::MinusOneToOne,
                    std::span<const ViewPixels> pixels = {});
RenderDelta fullSnapshot(std::optional<std::size_t> view = std::nullopt);
RenderDelta delta(std::optional<std::size_t> view = std::nullopt);
```

| Method | Contract |
|---|---|
| `create` | Takes the document and options by value and returns an owning `unique_ptr`. The session itself is neither copyable nor movable |
| `tick` | Advances the context using host time in seconds; repeated timestamps are allowed. `now` must be finite: NaN or an infinity throws `std::invalid_argument` and the tick does not advance |
| `tick` with `ingress` | Supplies a retained batch before systems run. The batch is checked whole first and throws before the tick advances if any entry fails; rules are in [retained batch ingress](subsystems/execution-context.md#retained-batch-ingress) |
| `tick` with `outcomes` | Also reports one `IngressOutcome` (`Applied` or `Filtered`) per ingress entry |
| `tick` with `timings` | Fills phase timings when the pointer is non-null. A null pointer disables those clock reads; see [Measure tick phases](../how-to/measure-tick-phases.md) |
| `setViews`, `setViewVolumes` | Register [display views](subsystems/system-viewdependent.md#multiple-views) before ticking, as records or as parallel lists. Indexed snapshots and deltas share one baseline. Changing the view replaces the live set. |
| `fullSnapshot` | Returns every current placement in `added` and replaces the extraction baseline |
| `delta` | Returns changes for the latest settled tick. Subsequent calls between ticks can consume [glyph atlas invalidations](subsystems/extract-text.md#glyph-atlas-meshes). See the [delta contract](subsystems/extract.md#one-delta-per-tick-contract) for baseline and pull timing rules |

Every `tick` overload appends pending runtime Inline warnings to
`document().inlineWarnings` and drains the scene's pending warning vector. It
also adds the ROUTEs a runtime Inline load bound (an IMPORTed endpoint) to
`routes()`: counted in `routesAdded`, or listed in `rejected` once with their
index into `Scene::routes`. Calling `context().tick()` directly bypasses both.

Extraction is separate from ticking: the host requests it with `fullSnapshot`
or `delta`. Delta and descriptor lifetimes follow
[Extraction pipeline](subsystems/extract.md#one-delta-per-tick-contract).

## Views and presses without a window

`runtime/extract/SessionView.hpp`, in `x3d::sdk` through `x3d/session.hpp`, is what `x3d render`
and `x3d run` look and click with. Call it between ticks. It reads the scene as of the last
one and leaves the session's delta and camera flags alone.

| Function | Contract |
|---|---|
| `sessionView(session, request)` | The navigation layer's camera: the bound Viewpoint's, that of `request.viewpoint` without binding it, one at `request.eye`, one that frames `request.frame`, or one that frames all the layer shows (`request.whole`). Throws `std::invalid_argument` for a request that has no answer |
| `findViewpoint(session, name)` | A Viewpoint by DEF, description or number from 1. The exception lists the ones there are |
| `aimAtPoint(session, view, x, y, width, height)` | What a press at that picture position meets: the pick, and the sensors or the Anchor that take the press. `x` and `y` run from 0 to 1 from the top left corner |
| `aimAtNode(session, view, node, width, height)` | A position where a press reaches the node, or `problem` with the reason and `blocker` with the node in the way. It tries the middle of each visible shape first, then finer grids, up to 6,000 positions and fewer in a scene of more than 250 shapes |
| `setPointer(context, aim.bearing)` | Puts the pointer there, for every layer. Follow with `setPointerButton(true)`, a tick, `setPointerButton(false)` and a tick |

A press resolves levels of detail and Billboards for the viewer of the session, also when `view`
is another one.

## SessionOptions

Options are consumed at construction. Changing the caller's options object
after `create` does not reconfigure the session.

`runtime::` and `codec::` on this page mean `x3d::runtime` and `x3d::codec`.
Most of these types also have a name in `x3d::sdk`; see the
[SDK facade](subsystems/sdk-facade.md).

For example, a host that decodes images on a worker thread answers `Pending`
until the pixels are there:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:texture-resolver"
```

### Host capability admission

Set `SessionOptions::hostCapabilities` to the profiles and additional
component levels your configured browser supplies. For example, a host that
supports Interchange and adds Networking level 3 can use
`sdk::HostCapabilities{{{"Networking", 3}}, {sdk::Profile::Interchange}}`.

Session creation checks the document's edition-qualified profile, annex
exceptions, and explicit component levels. A shortfall throws
`std::invalid_argument` before the session is created. An empty inventory
advertises no capabilities. Leaving the option disengaged selects the
generic SDK session for inspection and tolerant extraction. Document
validation remains available through `sdk::validate`.

Use `sdk::hostPrerequisiteShortfalls(capabilities, {4, 0})` to audit a
browser's X3D 4.0 capability inventory. It audits explicitly advertised levels
and the levels implied by named profiles, including prerequisites inherited
from lower levels. Each result identifies the claim and the required component.
`prerequisiteDefined` distinguishes a missing capability from an undefined
level in the published standard. The optional result is empty for editions
whose prerequisite tables are unavailable. Use the audit when preparing
or checking an inventory for session admission.

### Behavior and input

| Member and type | Default | Effect |
|---|---|---|
| `standardRuntime` (`bool`) | `true` | Attaches the standard behavior systems. `false` leaves their installation to the host; scene indexing, ROUTE resolution and extraction still run |
| `interaction` (`InteractionOptions`) | All flags `false` | Enables pointing-device sensors, Anchor activation and SDK navigation independently through `pointingSensors`, `anchors` and `navigation` |
| `anchorActivationHandler` (`AnchorActivationHandler`) | Empty | Receives the activation with authored fields and URL provenance when the Anchor system hands it to the host |
| `anchorCandidateHandler` (`AnchorCandidateHandler`) | Empty | Decides external Anchor urls one at a time, in place of `anchorActivationHandler`. See [Anchor activation](#anchor-activation) |
| `disNetwork` (`std::shared_ptr<dis::Network>`), `disOptions` (`DisOptions`) | Null, `{}` | Transport and settings of the standard runtime's DIS nodes. Without a network every DIS node acts standalone. See [DIS](subsystems/dis.md) |
| `physics` (`PhysicsOptions`) | No backend | With a `backend`, attaches §37 physics after the standard runtime with the given `fixedStep`, `maxSubsteps` and `maxFrame`; `physics()` returns the system. See [Physics](subsystems/physics.md#in-a-session) |
| `browser` (`BrowserState`) | Empty | What Scripts read from the host through `Browser`: `setRenderingProperties`, `offerOption(name, value)` for each option the host honours, and `setDescription`. `context().browser()` is the running copy, which Scripts change |
| `scripts` (`ScriptOptions`) | No engines | With one or more `engines`, attaches a `ScriptSystem` that runs every Script node; `scripts()` returns it. See [Scripts in a session](#scripts-in-a-session) |
| `startTime` (`double`) | 0 | `context().now()` until the first tick, which is the time a Script's `initialize()` reads. Set it when ticks carry [the time of day](subsystems/system-time.md#time-origin-absolute-epoch-vs-application-relative) |
| `hostCapabilities` (`std::optional<HostCapabilities>`) | Empty | [Host capability admission](#host-capability-admission) |
| `systems` (`std::vector<std::shared_ptr<runtime::System>>`) | Empty | Host Systems attached last, in vector order: each is offered every scene node, then added to the context. Null entries are skipped |

### Extraction and coordinates

| Member and type | Default | Effect |
|---|---|---|
| `geoProjection` (`std::shared_ptr<const runtime::geo::GeoProjection>`) | Null | Selects the built-in projection when null; otherwise retains the supplied projection for the context's lifetime. See [Geospatial](subsystems/geospatial.md#world-ownership-and-migration) |
| `meshOptions` (`MeshBuildOptions`) | `{}` | Passed unchanged to the extractor for tessellation, font metrics, external geometry and shader selection. Its shader options also configure the standard runtime's ShaderSystem. See [extraction seams](subsystems/extract.md#seam-points) |

### Resource resolution

| Member and type | Default | Effect |
|---|---|---|
| `textureResolver` (`TextureResolver`) | `makeNullTextureResolver()` | Supplies decoded URL texture pixels to extraction; the default returns `Failed` |
| `textureResolverWithBase` (`TextureResolverWithBase`) | Empty | Contextual texture callback; takes precedence over `textureResolver` |
| `assetResolver` (`AssetResolver`) | Null | Supplies LoadSensor and external geometry byte requests. With both asset callbacks absent, LoadSensor uses a failed-loading stub and external geometry receives an empty resolver |
| `assetResolverWithBase` (`AssetResolverWithBase`) | Empty | Contextual callback for LoadSensor and external geometry. Takes precedence over `assetResolver`. [External geometry contract](subsystems/extract-geometry.md#external-geometry) |
| `inlineResolver` (`runtime::InlineResolver`) | Empty | A nonempty value enables the standard runtime's deferred Inline system and supplies its fallback loader |
| `protoResolver` (`ProtoDeclarationResolver`) | Empty | Resolves EXTERNPROTO declarations still pending when the session starts, on later ticks. When empty, `assetResolver` supplies them if set |
| `baseUrl` (`std::string`) | Empty | Fallback source directory for Inline loading, textures, LoadSensor, external geometry, and Anchor activation |
| `parseLimits` (`ParseLimits`) | `{}` | Limits of each document loaded while the session runs (Inline, deferred EXTERNPROTO, `createNodes` text), counted afresh for each. The member's own `budget` is ignored; the session's applies. See [limits](subsystems/parse-readers.md#exposed-interface) |
| `budget` (`x3d::Budget`) | Empty | Caller cancel flag and deadline. `create` checks it before and between the scene builds and runtime attachment, `tick` before the tick changes anything; a stop throws `OperationCancelled`. Also governs extraction unless `meshOptions.budget` is set ([ADR-0099](../explanation/decisions/0099-parse-budgets-and-cancellation.md)) |

### Precedence and resource boundaries

- `interaction` alone selects the pointer systems. Each selected system
  installs once, in sensor, Anchor, navigation order, independent of
  `standardRuntime`.
- `anchorCandidateHandler` takes precedence when both Anchor callbacks are
  set. Both apply only when Anchor activation is enabled.
- With `standardRuntime = false`, the session still configures extraction and
  the selected interaction systems, including their `baseUrl` fallback.
- Contextual callbacks receive the authored URL and its recorded node source
  base, falling back to `baseUrl` when that base is absent. A failure from a
  contextual callback does not retry the plain callback.
- Asset-loaded Inline nodes can retain their original loader and source
  ancestry. When the runtime Inline system is enabled, that retained callback
  takes precedence over `inlineResolver` for its node. Supplying a fallback
  does not replace retained policies. See [Inline expansion](subsystems/inline-expand.md#seam-points).
- Parsing happens before `create`, under the limits given to the parse call.
  Session resolvers do not control earlier
  `parseFile` or `parseDocument` reads. See [Supply resources through the seams](../how-to/supply-resources.md).
- Attachment order is: standard runtime, physics, interaction systems,
  `systems`, then scripts. Systems tick in that order, except the
  `ScriptSystem`, whose prepareEvents runs ahead of every other system
  (§29.2.5).
- An audio backend needs [separate wiring](subsystems/sound.md); no
  `SessionOptions` member installs one.

### Scripts in a session

| `ScriptOptions` member | Default | Effect |
|---|---|---|
| `engines` (`std::vector<std::shared_ptr<runtime::ScriptEngine>>`) | Empty | Engines in preference order; the first becomes the `ScriptSystem`'s primary engine and the rest are added with `addEngine`. Empty leaves Script nodes inert |
| `browserName`, `browserVersion` (`std::string`) | `"x3d-cpp"`, `"4.1"` | Answers to `Browser.getName()` and `getVersion()` |
| `resolver` (`AssetResolver`) | Null | Fetches external Script url entries. Null uses `assetResolverWithBase` with each Script's source base, else `assetResolver`, else the IO-free null resolver |
| `sceneFactory` (`SaiContext::SceneFactory`) | Empty | Parser behind `Browser.createX3DFromString` and `createX3DFromURL`; `codec::makeStringSceneFactory()` is the SDK's |
| `worldUrl` (`std::string`) | Empty | Supplies `Browser.getWorldURL()`. A matching `#DEF` selects the initial Viewpoint even without a Script engine. A missing or ineligible name uses the normal default. |
| `tickBudget` (`std::chrono::milliseconds`) | 0, no limit | Time of all Scripts together in one tick. The rest [waits for the next](subsystems/system-script.md#time-of-one-tick) |
| `browserHandler` (`std::function<void(BrowserRequest)>`) | Null | Receives each `Browser.loadURL` and `replaceWorld` at the end of the tick that made it, in call order. Null: those calls throw in script code |

Script fetches use `AssetKind::Script`; `createX3DFromURL` documents use
`AssetKind::Inline`. A `Pending` answer retries on a later tick, so a host can
answer asynchronously. Scripts that arrive in a later
Inline are attached when the Inline loads. Engine selection and limits are in
[Script execution](subsystems/system-script.md).

The session never replaces its own world. A host follows a `LoadUrl` request
as it would an Anchor. For `ReplaceWorld` it makes the next session from
`codec::documentFromNodes(request.nodes, request.authorFields,
request.baseUrl, protoResolver, inlineResolver)`, a copy that shares no node
with the running scene, after `tick` returns ([ADR-0103](../explanation/decisions/0103-script-world-requests.md)).

### Anchor activation

A press and release on the same innermost Anchor activates it when a pointing
sensor has not claimed the press. The SDK skips empty entries in the authored
`url` list and tries the remaining entries in order. A `#Viewpoint` entry
binds the viewpoint with that DEF. Each missed viewpoint produces an
`Unresolved` diagnostic for that entry, then the SDK tries the next URL.
At a non-fragment URL, the SDK calls the configured handler:

| Handler | Call |
|---|---|
| `anchorCandidateHandler(activation, request)` | Once per external URL, in list order. `Ready` accepts it and ends the activation, `Failed` moves to the next entry, `Pending` asks about the same URL on a later tick until the Anchor leaves the scene or another click replaces the activation |
| `anchorActivationHandler(activation)` | Once, at the first external URL, with the whole list. The activation ends there |
| Neither | The SDK tries the next entry |

| `AnchorActivation` member | Meaning |
|---|---|
| `anchor` | Borrowed pointer to the activated node |
| `url`, `parameter`, `description` | Values of the corresponding authored fields. `url` preserves list order |
| `baseUrl` | Source directory from `Scene::nodeBaseUrls`, with `SessionOptions::baseUrl` as the fallback for a document parsed without a base |
| `requests` | One `ResourceRequest` for each `url` entry, including empty entries. Each has kind `AssetKind::Anchor`, the authoring node and field `url`, the same base, its zero-based list index, and the list size |
| `checkWorld(scene)` | Candidate handler only, during the call: whether the session's capabilities can present that parsed world. A rejected world adds a diagnostic and moves to the next entry |

The SDK never fetches `AssetKind::Anchor` requests. The host applies URL
fallback and confinement policy for external loads and owns world replacement,
window targets and back history. See [Asset resolution](subsystems/system-asset-io.md#resource-requests).

## Accessors

| Member | Return type | Meaning |
|---|---|---|
| `context()` | `X3DExecutionContext &` | Input, systems, events and runtime state |
| `extractor()` | `SceneExtractor &` | Render descriptors, diagnostics and scene-level extraction |
| `scene()` | `Scene &` | The owned document's scene |
| `document()` | `X3DDocument &` | The owned document and parse/runtime warning collections |
| `newInlineWarnings(std::size_t &cursor) const` | `std::span<const InlineWarning>` | Inline warnings appended since `cursor`; advances it. Valid until the next `tick` |
| `idOf(node)`, `nodeById(id) const` | `NodeId`, `X3DNode *` | A node's generation-checked identity, and the live node or null once it left the scene. Keep a `NodeId` instead of a pointer between ticks. See [Node identity and paths](subsystems/execution-context.md#node-identity-and-paths) |
| `pathOf(node) const`, `findByPath(path) const` | `std::optional<NodePath>`, `X3DNode *` | A node's DEF name or position, and the node a path names |
| `inScene(node) const` | `bool` | Whether the running scene holds the node, as of the last tick or edit call |
| `findDef(name) const` | `std::shared_ptr<X3DNode>` | The node with a DEF or `IMPORT AS` name, or null when none in the scene has it. `scene().resolve(name)` also finds a node that was removed |
| `itemPath(id) const` | `std::vector<PickPathStep>` | The nodes a placement of the last extraction comes from, from a root node to its Shape. Empty when one has left the scene |
| `setPointer(pointer)` | `void` | Points at a pixel of the `setSurface` size, a `WindowPointer`. The ray comes from the cameras of the session |
| `routes() const` | `const BridgeResult &` | ROUTE-resolution results from construction and later runtime Inline loads, including `routesAdded` and `rejected`; not a live route inventory |
| `revalidateShaders()` | `void` | Checks every §31 shader again on the next tick, after the callbacks of `SessionOptions::meshOptions.shaders` began to answer differently |
| `baseUrl() const` | `const std::string &` | `SessionOptions::baseUrl` |
| `navigation() const` | `const std::shared_ptr<runtime::NavigationSystem> &` | Null unless the session selected SDK navigation at construction |
| `navigationState()` | `NavigationState` | [Navigation values](#navigation-and-pointer-state) of the bound NavigationInfo and viewpoint |
| `pointerTarget() const` | `PointerTarget` | What a press at the present pointer would act on. See [Navigation and pointer state](#navigation-and-pointer-state) |
| `scripts() const` | `const std::shared_ptr<runtime::ScriptSystem> &` | Null unless `SessionOptions::scripts` named an engine |
| `physics() const` | `const std::shared_ptr<runtime::PhysicsSystem> &` | Null unless `SessionOptions::physics` had a backend. `physics()->bodyState(body)` reads a body's pose, velocities and sleeping |
| `pickAll(ray, capacity, view) const` | `PickHits` | One surface per placement, nearest first. Omit the ray to use the present pointer. An optional view index selects the navigation layer. |
| `pickPixel(view, x, y, capacity) const` | `PickHits` | Pick through a lower-left pixel of a [registered view](subsystems/system-viewdependent.md#multiple-views). Both pick methods default to `kMaxGraphWalkVisits` hits. |
| `pointingSensors(const PickResult &) const` | `std::vector<X3DNode *>` | Enabled sensors at a current pick's lowest applicable scope; a geometric query that does not require installed sensor systems or alter pointer/grab state |
| `interactionTargets(const PickResult &) const` | `InteractionTargets` | The current pick's sensor and Anchor candidates for the installed interaction systems. See [Host-owned navigation](subsystems/system-pointing.md#host-owned-navigation) |
| `anchorDiagnostics() const` | `const std::vector<runtime::extract::ResourceDiagnostic> &` | Reports accumulated by this session for missed in-scene Anchor viewpoint URLs, in attempt order. Empty when there are no misses or Anchor activation is disabled |

`context`, `extractor`, `scene` and `document` also have const overloads
returning const references. Accessors borrow session-owned state. Pointers in
pick results borrow node lifetime. Discard the pick and its results before
removing their nodes. Copy individual Anchor diagnostic entries before a tick
that may append more.

### Navigation and pointer state

| `NavigationState` member | Meaning |
|---|---|
| `offered` | The modes the bound NavigationInfo allows, one `sdk::navigationModeBit(mode)` each |
| `speed`, `avatarSize`, `visibilityLimit` | The NavigationInfo fields, or their X3D defaults when none is bound |
| `nearDistance`, `farDistance` | The bound viewpoint's fields, -1 when not set |
| `boundViewpoint` | Index of the bound viewpoint in `context().sceneViewpoints()`, or -1 |

A viewpoint menu:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:viewpoint-menu"
```

| `PointerTarget` member | Meaning |
|---|---|
| `hit`, `point` | Whether the pointer is over geometry, and where in world space |
| `sensor`, `anchor` | What a press would activate: a pointing sensor, an Anchor, or both when the sensor is directly in the Anchor. Neither while navigation holds the pointer |
| `description` | The description of that sensor, or the Anchor's when the sensor has none |

`setPointer` takes a window position, from the top left corner. A click is a press, a tick, a release and a
tick, because a tick takes one change of the button. A walk key is held until it is released:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:click-and-walk"
```

A host that draws with a projection of its own passes a ray instead, here with a pick at the same place:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:pointer"
```

## Live scene edits

Hosts change a running scene with these members
([ADR-0126](../explanation/decisions/0126-live-scene-edits-in-c.md); C:
[Editing a running scene](c-api/sessions.md#editing-a-running-scene)). Each
edit changes the scene when it is made; transforms, bounds, sensors and the
render feed follow at the next `tick`. Call them between ticks. A refused edit
throws `SceneEditError`, whose `kind` names the rule, and leaves the scene as
it was.

| Member | Behavior |
|---|---|
| `childNodes(parent, field) const` | The nodes in a node field, or the root nodes for a null parent. A PROTO instance answers for its interface fields. |
| `outline(open, maxRows)` | The scene as an indented list, for a scene tree: the root nodes, and below each node of `open` its children in every node field and an Inline's loaded scene. An `OutlineRow` has the node, its place, its depth and the PROTO it stands for. `truncated` says that there are more than `maxRows` rows. |
| `createNodes(text[, limits, maxRoots, problems])` | Parses scene text into root nodes outside the scene. See [Nodes from text](#nodes-from-text). |
| `readNodes(text, limits[, maxRoots, problems, loadProtos])` | The first half of `createNodes(text)`: the document, for a host that looks at new nodes before `createNodes(document)` makes them part of the session. That overload also takes a document of the host's own making, whatever its profile, with its PROTO instances expanded. Without `loadProtos` no EXTERNPROTO is fetched. |
| `insertNode(parent, field, index, child)` | Places a node in an inputOutput node field (empty field: the child's containerField; past the end appends) or among the roots. A node already in the scene is shared. An SFNode or MFNode field of a PROTO that feeds several body fields reaches all of them or none. See [Refused insertions](#refused-insertions). |
| `removeNode(parent, field, index)` | Takes a node out of a slot and returns it. A node left with no placement leaves the scene with its subtree and its ROUTEs, and a PROTO instance with its body peers. `NoNode` when the index is empty. |
| `addRoute(from, field, to, field)`, `removeRoute(...)` | ROUTEs between nodes in the scene with the rules of a document ROUTE; PROTO interfaces are followed. `UnknownField`, `NotRouteable`, `TypeMismatch`, and `NoRoute` from `removeRoute`. |
| `editScene(edits[, check])` | Makes several `SceneEdit`s as one change of the scene, or none of them. Returns where each edit put its node or took it from. See [Several edits at once](#several-edits-at-once). |
| `checkEdits(edits[, check])` | Throws what `editScene` would throw now, and changes nothing. |
| `placements(node)` | Each place that holds a node: parent, field and index, with a null parent for the root nodes. A place in a PROTO body that an interface field stands for is that field of the instance. StaticGroup children are left out. |
| `authored()` | An `AuthoredScene`, good until the next edit: `tree`, `placeOf` and `routes` read the scene as its author wrote it, and `worldBoxes` gives the world box of each place of a node. A PROTO instance has its interface fields and no body, and an Inline the root nodes of its content. `changedSince(revision)` names the nodes whose children changed after a `sceneTopologyRevision()`, or nothing when they cannot be named. |
| `writeScene([encoding, at, omitted, maxBytes])` | The scene as it is now, as XML, ClassicVRML or JSON text that loads back into the same scene, or into the node `at` with the PROTO declarations it needs. It has the edits, field writes and ROUTEs since the document loaded. Comments and layout are lost, an animated value is saved as it stands, and nodes that a Script built are saved like any others. Nodes and PROTOs that share a name get a number. A 4.0 document whose content now needs X3D 4.1 is written as 4.1; a 3.x document is raised within 3.x only, because 4.0 reads some of its content differently. `omitted` receives a sentence for each thing the text cannot say. `std::length_error` past `maxBytes`. |

The edits take the parent as a plain pointer and the child as a `std::shared_ptr`, as `createNodes`, `findDef`
and `childNodes` give it. `placements` takes a `std::shared_ptr` too, and `NodeSlot::parent` is one. A
`PathKey` such as `item(id).path` is a vector of `const X3DNode *`: `itemPath(id)` gives the same nodes with
their DEF names and places.

### Refused insertions

| `insertNode` error | When |
|---|---|
| `UnknownField`, `NotNodeField`, `NotWritable` | The field does not exist, holds no nodes or cannot be written |
| `Occupied` | The SFNode field is full |
| `Contains` | The child contains the parent |
| `Refused` | The scene's rules, or a node type that the field does not take, such as a Box in `children` or a Material among the roots. A node type that the host registered is not checked |

### Nodes from text

`createNodes` parses with `codec::parseSceneText`, within the scene's declared profile and
components.

| Part of the text | What becomes of it |
|---|---|
| PROTO interfaces, body peers, ROUTEs, author fields | Join the session. The peers run while their instance is placed |
| EXTERNPROTO | Loads through `SessionOptions::protoResolver`. One still pending is filled in after its nodes are placed. One that fails is reported in `document().protoWarnings` |
| DEF and IMPORT names | Stay local to the text. A ROUTE to an imported node binds when its Inline has loaded |
| More than `maxRoots` roots | `TooManyRoots`, and nothing is created |
| An unknown node, a bad value, a USE of an unknown name, a ROUTE that does not bind | Left out or replaced, with a `SceneTextProblem` (line, message, `isRoute`) in `problems`. The rest of the text still becomes nodes |

### Several edits at once

`editScene` applies its edits in order, or none of them.

- An edit can insert, move or remove a node, remove it from every place, or add or remove a
  ROUTE.
- A place is a parent and field, in front of a sibling (`before`) or at the end.
- Each edit is checked against the scene that the ones before it leave, so it can place nodes in a
  node that an earlier one placed. ROUTEs are bound last.
- `Ambiguous` means that a node or sibling has several places and the edit names none.
  `SceneEditError::edit` is the index of the refused edit.
- `check` hears of each place that is taken or left, with how often and how deep its parent stands
  in the scene. It refuses the batch by throwing.

A batch inserts a Transform and puts a Shape in it:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:batch-edit"
```

A node that `editScene` moves never leaves the scene: its clocks run on, a bound
Viewpoint stays bound, its Script is not shut down, and its ROUTEs and `NodeId`
last. A refused batch sends no event and starts no Script, but
input filters of the host can have been asked about its earlier edits, so they
must not have side effects. As with `removeNode`, the events that a removal
causes deliver writes that were queued before the batch.

An insertion or removal costs what the edited list and the nodes that come or
go cost, not what the scene costs, for root nodes and PROTO instances as for a
Group's children. The nodes that stay in the list are compared, not looked up
again: with 10,000 siblings, an edit with its tick and delta takes about 2 ms.
The tick and the render feed that follow do too, within the
[limits of a scoped delta](subsystems/extract-deltas.md#scoped-structural-deltas).
A removed subtree that holds a StaticGroup, or a LayerSet among the roots, reads
the whole scene again. So does the render feed after a move, or after edits of two
child lists between two ticks: that delta is a
[replacement](subsystems/extract-deltas.md#replacement-deltas).

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:scene-edits"
```

## Diagnostics, errors and lifetime

### Scene acceptance and exceptions

Parse failures can throw before session construction. Warning collections,
ROUTE rejections, skipped geometry and partial extraction are separate
[scene acceptance checks](../how-to/integrate-a-native-host.md#2-check-the-scene-before-you-accept-it).

Session methods propagate allocation, backend and callback exceptions rather
than translating them into a result type. Exceptions can leave partial effects;
rollback is not promised. `InlineCycleError` has the specific warning
conversion described in
[Inline expansion](subsystems/inline-expand.md#fetched-and-runtime-diagnostics).

### Destruction and borrowed state

One thread drives the context and extractor. Every native call and node
callback must finish before destruction. Destroying the session while its
callbacks cannot retire calls `std::terminate`.

The document, context and extractor have dependency-ordered lifetimes.
References returned by accessors cannot outlive the session. Copying a document
with shared nodes does not create an independent mutable graph for another
live activation; see [Activation ownership](subsystems/activation-ownership.md).

Resource callbacks are retained by value and may retain host objects through
their captures. Host state borrowed by those captures must remain valid while
the callbacks can run, including loaders retained by an Inline scene.

## Related

- [Native host contract](native-host-contract.md)
- [SDK facade](subsystems/sdk-facade.md)
- [Integrate a native host](../how-to/integrate-a-native-host.md)
