---
title: Extraction pipeline
summary: What to draw and what changed since the last frame, as read from SceneExtractor by a renderer.
tags: [subsystem, extract, scene-extractor, mesh-builder, packed-mesh, render-item, nurbs]
updated: 2026-12-23
related:
  - ../../explanation/architecture.md
  - extract-textures.md
  - extract-topology.md
  - extract-deltas.md
  - extract-geometry.md
  - gltf-export.md
  - ../../explanation/decisions/0015-extraction-pull-per-path.md
  - ../../explanation/decisions/0040-nurbs-tessellation-first-party.md
---

# Extraction pipeline

`SceneExtractor` turns the running scene into a flat list of placements to
draw. A renderer reads descriptors such as `RenderItem`, `MeshData`,
`MaterialDesc` and `CameraDesc`, and never walks X3D nodes. `RenderDelta` says
which placements changed since the last read. The SDK has no graphics API of
its own.

Include `x3d/extract.hpp`. A `RuntimeSession` owns an extractor:
call `session->fullSnapshot()` and `session->delta()`, and reach the rest
through `session->extractor()`. The names below are in `x3d::sdk`.

[Members of the drawing data](extract-members.md) lists what `MeshData`, `MaterialDesc`, `TextureRef`,
`LightDesc`, `CameraDesc` and `BackgroundDesc` hold.

The code blocks of this page are parts of `include/x3d/tests/sdk_reference_examples_test.cpp`, a program that
the tests run. In the Markdown source each is a line that names its part, such as `renderer`; the
code stands there between `[start:renderer]` and `[end:renderer]`.

## Reading a frame

One full snapshot, then one delta after each tick. Apply both the same way:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:renderer"
```

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:frame-loop"
```

### RenderDelta

| Member | What to read again |
|---|---|
| `removed` | Nothing: drop the item. Apply before `added`, which can reuse the ID |
| `added` | The whole `item(id)` |
| `updatedTransform` | `worldTransform` |
| `updatedGeometry` | `geometry`, `mesh` and `geometry_ext` |
| `updatedMaterial` | `material` and `shaderProgram` |
| `updatedSkinPose` | `skin`; the pose comes from `skinFrame(id)` |
| `cameraChanged` | `camera()` |
| `lightsChanged` | `snapshotLights()`, and `lightsOf(id)` of every live item |
| `backgroundChanged` | `background()` |
| `fogChanged` | `fog()` and `snapshotLocalFogs()` |
| `truncated` | The walk hit a [limit](#walk-limits), so the delta is a partial view |
| `replacement` | Set when every live ID was replaced; holds the [reason](extract-deltas.md#replacement-reasons) |

The four `Changed` flags compare with the value the previous delta saw, and are
all true on a `fullSnapshot()`. No flag covers these calls:

| Call | How to tell that it changed |
|---|---|
| `projectors()`, `environmentLights()` | `projectedLightRevisions()` counts the changes of both lists since its last call. The two `Bindings` counters stand still while only values such as a position or an intensity change |
| `headlight()`, `layers()`, `renderedTextures()`, `generatedCubeMaps()` | Read each frame |
| `particleFrame(id)`, `particleMesh(id, right, up)` | Read each frame for an item with `particles` |

What each kind of edit costs, and which edits replace every ID, is in
[Extraction delta contracts](extract-deltas.md).

### One-delta-per-tick contract

`delta()` returns an empty delta while between-tick field changes await
propagation. With changes settled, `delta()` returns a full snapshot if it
needs a baseline. An explicit `fullSnapshot()` reads the live scene, including
stored values pending propagation. Tick first for a snapshot that agrees with
the context's derived state.

A second delta in the same tick normally reports only text or
[glyph atlas invalidations](extract-text.md#glyph-atlas-meshes).
Changing the view index, replacing the indexed eye within that tick,
changing the indexed layout surface or advancing the topology revision
returns a [replacement delta](extract-deltas.md#replacement-deltas).
The guard uses `tickGeneration()`, so repeated timestamps remain valid.
The dirty set covers only the latest tick: when an unread earlier tick had
changes, `delta()` returns a replacement delta (every old ID removed, every
current ID added). Consume each tick before advancing again to keep deltas
incremental.
See [host mutation rules](../native-host-contract.md#mutation) for the order of
between-tick writes, ticks and extraction.

### Threading contract

One thread drives an extractor and reads its results, const queries included.
To hand work to other threads, copy descriptors, or keep the shared handles:
`MeshRef`, `PackedMeshRef`, `TexturePixelsRef` and `LightFrame` never change
after they are published.

## RenderItem fields

`item(id)` returns the placement. The reference is valid until the next
mutation or extraction.

| Field | Meaning |
|---|---|
| `worldTransform` | World matrix of this placement |
| `geometry` (`GeomId`) | Key for a mesh upload cache: equal keys mean identical geometry. `contentVersion` is opaque and never repeats during the extractor's lifetime. See [geometry content identity](extract-deltas.md#geometry-content-identity) |
| `mesh` (`MeshRef`) | The mesh in the node's local frame, immutable and shared by every placement with equal content. Never null; empty for a packed item ([ADR-0045](../../explanation/decisions/0045-shared-mesh-instancing.md)) |
| `geometry_ext` | Test `is_packed()` first. When true, draw `geometry_ext.packed`, the buffers of an [external geometry](extract-geometry.md#external-geometry) resolver, in place of `mesh` |
| `material` (`MaterialDesc`) | Phong, Physical or Unlit parameters, [textures](extract-textures.md), and line, point and fill properties. `acoustic` holds the §12.4.1 AcousticProperties for a host's acoustic engine, and is absent without one |
| `shaderProgram` | The selected [shader](shaders.md), or absent |
| `skin` | H-Anim skin binding and pose version. Skin on the GPU with `skinStream(id)` and `skinFrame(id)`, or take `deformedMesh(id)`. See [H-Anim](hanim.md) |
| `particles` | Only on a ParticleSystem. `mesh` is the template of GEOMETRY particles and empty otherwise; see [Particle systems](particles.md) |
| `volume` | Only on a volume data node, whose `mesh` is the box of its dimensions; see [Volume rendering](extract-volume.md) |
| `lights` | Indices into `snapshotLights()`; see [Light frames](#light-frames) |
| `localFog` | Index into `snapshotLocalFogs()`, or -1 for the bound Fog. The LocalFog with the longest scope path wins; for equal scopes the last scoped fog or the first root fog. Each USE placement has its own world-space range. `fogOfItem(item, boundFog, localFogs)` returns the fog that applies |
| `clipPlanes` | Up to six enabled ClipPlanes in world space (§11.4.1; six is the Annex F.5 minimum, and later planes are dropped). A point is visible when `ax + by + cz + d >= 0`. A plane affects its following siblings and their subtrees. Disabled planes and planes under a zero scale are left out |
| `beyondVisibilityLimit` | The item's origin is past `Viewpoint.farDistance` or `NavigationInfo.visibilityLimit`. A hint: the host may skip drawing |
| `layer` | Ordinal of the item's entry in `layers()`; see [Layering](layering.md) |
| `viewport`, `clip` | Parts of the surface to project into and to scissor to. `viewportRegion` and `clipRegion` convert them to pixels |
| `castShadow` | `X3DShapeNode.castShadow`. The host computes shadows ([ADR-0028](../../explanation/decisions/0028-shadow-visibility-seam.md)) |
| `renderedTexture` | The RenderedTexture whose `children` hold the item, or null. Draw such an item only into that texture ([Textures](extract-textures.md)) |
| `role` | `Visual`, or `CollisionProxy` for §37 collision geometry emitted with `MeshBuildOptions::emitCollisionProxies` |
| `path` (`PathKey`) | The node chain from a root to the shape: the identity of the placement |

Choose between the two mesh forms like this:

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:item-mesh"
```

A [triangular IndexedFaceSet](extract-geometry.md#triangular-indexedfacesets)
with pending crease smoothing generates its normals and default texture
coordinates on the first read of its mesh. Include that read when you measure
load time or memory ([ADR-0115](../../explanation/decisions/0115-session-load.md)).

## Extractor calls

| Call | Returns |
|---|---|
| `fullSnapshot(view)`, `delta(view)` | A `RenderDelta`. The optional index selects a [registered view](system-viewdependent.md#multiple-views). `RuntimeSession` has the same two calls; use those, since they also report loaded textures to the scene |
| `item(id)`, `itemCount()` | One item, and the number of allocated slots. Slots of removed items count, so track the live set from deltas |
| `placement(path)` | The live item drawn for a path, such as a pick's |
| `placementOrder()` | The live IDs in drawing order. Use it instead of ID order; see [Placement identity](extract-deltas.md#placement-identity) |
| `localBounds(id)`, `sceneWorldBounds()` | An item's box in its mesh's own frame, and the world box of the main scene. The second counts a particle system's template, not its live particles |
| `visiblePlacements(views, masks)` | Which items each view can see; see [Placement visibility](#placement-visibility) |
| `camera()`, `background()`, `fog()`, `headlight()` | The navigation layer's values. The first three take a layer node to read another layer |
| `currentBackground()` | `background()` without clearing its `backgroundChanged` flag |
| `layers()` | The layers to draw, bottom first; see [Layering](layering.md) |
| `snapshotLights()`, `lightsOf(id)`, `lightFrame()` | The lights and each item's set; see [Light frames](#light-frames) |
| `lights(node)` | A fresh list for one RenderedTexture's scene, or for the main scene. `lightsOf` indices do not refer to it |
| `projectors()`, `environmentLights()` | §42 texture projectors and X3D 4.1 EnvironmentLights. Test scope with `projectorApplies` and `environmentLightApplies` |
| `renderedTextures()`, `generatedCubeMaps()` | Images for the host to draw this frame; see [Textures](extract-textures.md) |
| `fontLibraries()`, `invalidateText()`, `invalidateGlyphs(atlas)` | Fonts to load, and how to lay Text out again when fonts or an atlas change; see [Text extraction](extract-text.md) |
| `boundingBoxDisplays()` | One box per placement with `bboxDisplay` TRUE, in the node's frame; `world` maps it out. An authored `bboxSize` wins over the computed box (§10.3.1). A host can ask every frame: a scene that displays no box is not walked |
| `disPduVisuals()` | Radio PDU placements whose `whichGeometry` is not -1, for the host to draw (§28.4.4 to §28.4.6) |
| `geoMetadata()`, `resolveGeoMetadata(node, &chosen)` | See [Geospatial metadata](#geospatial-metadata) |
| `skippedGeometryCounts()`, `failedGeometryCounts()`, `geometryDiagnostics()` | Unsupported geometry by node type, failed external geometry by node type, and the latest refusal of each node |
| `budgetExceeded()`, `droppedForSize()` | Whether the last walk stopped early, and how many geometries it dropped; see [Walk limits](#walk-limits) |

A host that drives an extractor without a session constructs
`SceneExtractor(ctx, scene, meshOptions, textureResolver)`. Both borrowed
arguments must outlive it, and it passes `takeTextureLoads()` to
`reportTextureLoads(ctx, loads)` after each snapshot or delta.

### Camera data

`camera()` returns a `CameraDesc`: the view matrix, the field of view and the
clip planes. `fieldOfView` spans the shorter side of the viewport, as X3D
defines it, so pass it through `verticalFov` or `projection` before you use it
as a vertical angle. An OrthoViewpoint sets `ortho` and `orthoFieldOfView`.

| Member / call | Meaning |
|---|---|
| `nearPlane` | Viewpoint `nearDistance` when positive, else the bound NavigationInfo's `avatarSize[0] / 2` (§23.4.4), else 0.1 |
| `farPlane`, `farLimited` | Viewpoint `farDistance` when positive, else a positive finite `visibilityLimit`. With neither, `farLimited` is false and the finite hint defaults to 10000, increasing for a near plane at or beyond that distance |
| `cameraChanged` | Differs from the previous camera handed out for the same layer |
| `ctx.viewpoints(layer)` | Every Viewpoint / OrthoViewpoint of the layer in document order: `NodeId`, description, authored world pose (no navigation offset), the `CameraDesc` it gives when bound, whether it is bound, and its enclosing ViewpointGroups (§23.4.7: description, `displayed`, `retainUserOffsets`, `inRange` against the layer's viewer) with `usable` (every group in range) and `listed` (usable and every group displayed) |
| `ctx.sceneViewpoints()` | Every layer's viewpoints in scene document order: layer zero's list, with each LayerSet layer's list where the LayerSet stands among the roots. `bound` is each viewpoint's state in its own layer. |
| `verticalFov(cam, aspect)` | `fieldOfView` as a vertical angle: unchanged for a wide viewport, widened for a tall one |
| `projection(cam, aspect)` | GL clip-space perspective or orthographic matrix (`CameraFit.hpp`) |
| `lookAt(eye, target, up)` | World->camera matrix |
| `fitClipPlanes(cam, bounds)` | Near and far that cover a world box |
| `fitCamera(bounds, fov, direction, margin)` | A camera framing a world box from `direction`, for a scene with no bound Viewpoint. The runtime's own unbound viewer stays at the Viewpoint default position (0 0 10) |

### Light frames

`lightFrame()` returns a `shared_ptr<const LightFrame>`: the light list and
each live placement's light set as one immutable value, so a host can hand it
to worker threads without reconciling `snapshotLights()` against `lightsOf()`.

| Member | Meaning |
|---|---|
| `revision` | Advances exactly when `lights`, `sets` or `setOf` change; an unchanged frame is the same object |
| `lights` | The light list every index refers to (equal to `snapshotLights()` at the call) |
| `sets` | Each distinct set of light indices once, so equal sets can share a GPU buffer |
| `setOf[id]` / `lightsOf(id)` | A `RenderItemId`'s set index (`kNoSet` when not live) / its set |

- An Inline with `global` FALSE, the default, keeps the global lights and texture
  projectors of its scene inside it (§9.4.2): they arrive with `global` FALSE and
  the Inline as their scope. In a file that declares a version before 4.0, which
  has no such field, they reach the whole scene.
- Membership: global lights, plus scoped lights whose full `scopePath` is a
  prefix of the item's path (USE instances scope separately; a root-level
  scoped light is scene-wide). Selection changes retag inside the same frame.
- A published frame never changes. Keep it as long as a worker reads it; read
  a new one after a `delta()` or `fullSnapshot()` when the revision moved.
- `lightApplies(light, item)` is the same membership rule for one light and
  one placement, for a host that holds `LightDesc`s without their snapshot
  indices (the example renderers' per-layer light lists).
- `lightFalloff(light, pointWorld)` is the §17.2.2.3 factor
  `on × attenuation × spot` on the CPU, for checking shader implementations.
  §17.2.2.3 measures the attenuation distance in the light's coordinate
  system, so `radius` and `attenuation` arrive resolved to world units: under
  an ancestor scale `s` the radius is `s × radius` and the coefficients are
  `c1`, `c2 / s` and `c3 / s²`, and a consumer uses world distances with
  both. A non-uniform scale uses its largest axis for `s`. The factor
  multiplies ambient, diffuse and specular.

### Bound background value

`background()` returns the bound Background or TextureBackground as one value.

| Member | Meaning |
|---|---|
| `node` | The bound node, or null |
| `orientation` | Its ancestors' rotations, one after the other, without their translations and scales (§24.2.1). A USE'd bindable node resolves through its first scene-graph path |
| Colours, angles, `transparency` | As authored |
| Six faces | `TextureRef`s with the source base; Url faces resolved through the configured texture callbacks. Pending and Failed stay visible in `resolvedPixels.status`, and the authored URL list keeps its fallback order |
| `revision` | Advances when any of the above changes, including binding, a rotation-only ancestor edit, or a face turning Ready; equal revisions mean equal values |
| `backgroundChanged` | The revision differs from the one the previous `background()` call returned |

### Geospatial metadata

`SceneExtractor::geoMetadata()` returns each GeoMetadata node in the current
scene with its description, document base, alternate URLs, associated nodes,
and recognized Table 25.5 entries. An empty association means the entire scene.
The summary keeps authored order and repeated `dataUrl` values. Values from an
attached MetadataSet are included using their named metadata fields. Unknown
keys remain in the scene for round-tripping.

Discovery performs no I/O. A host can call
`SceneExtractor::resolveGeoMetadata(node, &chosen)` to consult its configured
resolver for an external description. Requests use `AssetKind::Metadata` and
carry the authored URL, base directory, and candidate index. A failed candidate
advances the list. A pending candidate holds its place for that attempt.
The host interprets the returned bytes in the indicated metadata format.

## Placement visibility

`visiblePlacements(views, masks)` tests every item against up to sixteen
[`ViewVolume`](system-viewdependent.md#multiple-views) records and leaves the
delta baseline alone. Allocate `itemCount()` masks. Bit `i` of `masks[id]` is
set when view `i` can see the item.

- Each view brings its own matrix, depth range and pixel size. Its eye is
  unused. A view without a size keeps every point, line and splat item, whose
  width on screen is unknown.
- The test is conservative: it can keep an item that is out of view, never
  drop one that is visible. [ADR-0123](../../explanation/decisions/0123-placement-visibility.md)
  defines the expansion and the CAVE path.
- A skinned item is bounded without skinning it. Each joint's bind-pose box
  goes through its palette matrix, and the union grows by the Humanoid and
  Joint displacer offsets. A non-finite pose or bind value falls back to
  skinning.
- The first query builds world bounds in blocks. Later queries refresh only
  added, moved, remeshed and reposed items and refit their blocks. Local
  bounds and splat radii are cached by mesh, so a moved item recomputes only
  its world box. Material changes refresh shader and screen-size exceptions.
- Particle bounds refresh on the first query of each tick, and so do skin
  bounds when the query comes before the delta. A full snapshot clears the
  cache.

`Frustum`, `reverseProjection`, `offAxisView`, `offAxisProjection` and
`reverseOffAxisProjection` in `x3d::sdk` help build the views.

## Walk limits

A hostile or very large scene cannot make a snapshot run without end or fill
memory with generated geometry. Three `MeshBuildOptions` caps stop it, and `RenderDelta::truncated` reports each:

| Option | Default | Caps | Also reported by |
|---|---|---|---|
| `maxWalkVisits` | 1,000,000 | Node visits of each walk. The geometry, light and LocalFog walks each have their own count | `budgetExceeded()` |
| `maxMeshVertices` | 64,000,000 | Positions of one geometry. A larger geometry is dropped | `droppedForSize()` |
| `maxSceneVertices` | 64,000,000 | Positions of all the distinct meshes the extractor keeps, texture-transformed copies included, at about 40 bytes each. Picking keeps its own meshes under the same limit | `droppedForSize()` |

- The first geometry that does not fit in `maxSceneVertices`, and every one built
  after it in that snapshot or delta, is dropped. It stays out until it is edited
  or the next `fullSnapshot()`. A texture-transformed copy that does not fit keeps
  the untransformed coordinates instead.
- A pick treats a geometry that does not fit as its bounding box and sets
  `budgetExceeded`.
- Placements that the same lights reach share one light list, so lights and
  placements multiplied by a DEF/USE graph do not multiply each other.
- A walk spends one visit per node on each placement path. A Transform, Shape
  and Box placement costs three, and so does each further USE of it.
- A DEF/USE graph that fans out to `2^depth` paths gives one item per path until
  the visits run out ([ADR-0037](../../explanation/decisions/0037-graph-walk-traversal-budget.md)).
  A child listed twice under one parent is one path
  ([placement identity](extract-deltas.md#placement-identity)).
- ElevationGrid, GeoElevationGrid, Extrusion and
  [validated triangle lists](extract-geometry.md#triangular-indexedfacesets)
  are checked for size before tessellation, other geometries after it.
- `MeshBuildOptions::budget` (`sdk::Budget`) adds a cancel flag and a deadline,
  checked on every visit. A stop throws `OperationCancelled`; call
  `fullSnapshot()` before the next delta
  ([ADR-0099](../../explanation/decisions/0099-parse-budgets-and-cancellation.md)).

Other bounds apply per input, without throwing:

| Input | Bound |
|---|---|
| `fanCount`, `stripCount`, `vertexCount` | Each run is clamped to the coordinates left; a negative count adds none |
| Non-convex face or Extrusion cap (`earClipPolygon`) | About 4M containment tests per polygon, then the remaining ring is fanned |
| Extrusion spine | The "fewer than two distinct points" check is one pass |
| Texture containers (`refOf`: MultiTexture, cube faces, ComposedTexture3D) | 8 nesting levels and 4,096 refs per slot; refs past either come back empty |
| MultiTextureCoordinate inside a MultiTextureCoordinate | Skipped (§18.4.4 allows only single texture coordinate nodes) |
| NURBS trim triangulation | See [Extract geometry](extract-geometry.md#patch-and-trim-fields) |
| Volume ray marching | See [Extract volume](extract-volume.md) |
| `fieldOfView` outside (0, π) in `CameraFit.hpp` | `usableFov` substitutes the default 0.7854 |

### What the walk enters

- The walk follows the node fields that place content
  ([Scene edges](scene-graph.md#scene-edges)). A ParticleSystem is one item; its
  emitter, physics and template are not walked.
- §37 collision geometry under a RigidBodyCollection or a CollisionSensor's
  `collider` is not walked (§37.4.11) unless
  `MeshBuildOptions::emitCollisionProxies` is set. A CollidableShape placed in
  the transformation hierarchy draws as `Role::Visual` (§37.4.3).
- For a simple Shape with a Box, Cone, Cylinder or Sphere and either no
  Appearance or a plain Phong Material, a full snapshot reads the typed fields
  directly. Visits, dependencies and results are the same.

## How a delta is built

- `DirtyTracker` supplies the tick's changed nodes in first-write order.
  Transform flags update placement matrices, `DirtyField` refreshes geometry
  or material dependencies, and structural dirtiness takes a scoped walk or
  replaces the baseline ([structural deltas](extract-deltas.md#structural-deltas)).
  See [Dirty tracking, transforms and bounds](dirty-bounds-transform.md).
- Every output lives in side tables keyed by node pointer or dense ID. The
  extractor does not write to nodes.
- The eye position and up vector are read once per `fullSnapshot()` or
  `delta()`, not once per Switch, LOD or Billboard.
- A transform source with one dependent placement records its ID directly.
  Other sources use the reverse index. Each affected item gets one transform
  update per tick even when several dirty ancestors reach it.
- For a Shape under a verified, unshared chain of plain Transform, Group and Inline
  nodes, `delta()` can copy the last Transform's world matrix when propagation
  marked it `DirtyWorldTransform`. The sharing check counts inactive paths
  and implicit edges from Inline nodes to mounted roots. If the context and
  extractor disagree on mounts, placements use their stored paths.
  A hierarchy revision invalidates this index.
- Shared or unverified paths accumulate their own products. Consecutive
  placements can reuse the product of their common path prefix, and
  `TransformSystem::localMatrix` results are shared across paths until a
  relevant field changes. View-dependent placements account for the current
  viewer pose. See `runtime/extract/tests/scene_extractor_delta_perf_test.cpp`.

### Finding light changes

- The light walk visits only nodes on a path to a light, which the scene census
  finds once per topology change and a scoped edit updates. A moving light
  costs its own paths and a re-tag of the live items. The census keeps the
  paths to EnvironmentLights and texture projectors in the same way, for
  `environmentLights()`, `generatedCubeMaps()` and `projectors()`. While the
  scene topology has changed and no snapshot or delta has read it, these calls
  walk the whole scene.
- `LightSystem::collect` records its own dependencies (`LightDependencies`):
  every node on a path to a light, including disabled lights, and to each
  Switch/LOD it selects through, plus the current choice of each LOD the
  geometry walk does not already track.
- These cover the graph the light walk reads, which includes subtrees the
  geometry walk skips (`visible=FALSE`, a Transform scale with a zero
  component (§10.4.4), `Collision.proxy`), so a light change there notifies too.
- The `lightsChanged` comparison runs only when one of those dependencies has
  a field, transform, child or selection change (a bounds-only change cannot
  move a light), the scene's structure changed, a selection changed while a
  light sits below a Switch or LOD, or the frame above a light changed because
  a Billboard or a layout node on its path follows the viewer or the surface.
  Unrelated animation, and head motion with no light under such a node, leave
  it false.

### Seam points

- `MeshBuildOptions` configures tessellation density, font metrics, and the optional external geometry resolver. Geospatial conversion uses the execution context's retained `GeoProjection`; the extractor has no separate projection override. See [geospatial ownership](geospatial.md#world-ownership-and-migration).

- `TextureResolver` — supplied at `SceneExtractor` construction; the SDK never decodes image bytes. The resolver is called per `TextureRef` with `Source::Url`; its result lands on `TextureRef::resolvedPixels`. Default is `makeNullTextureResolver()` (always `Failed`). See [Texture extraction](extract-textures.md).

- External geometry resolution handles nodes outside the built-in mesh builder.
  `SceneExtractor` passes the authoring base and configured resource callback
  to the contextual resolver. It publishes a packed item for a valid Ready
  result and exposes refusal diagnostics alongside skip and failure counts.
  [External geometry contract](extract-geometry.md#external-geometry)

- `X3DExecutionContext` (runtime dependency) — provides `dirtyTracker()` (the `DirtyTracker` read by `delta()`), `tickGeneration()` (the monotonic advance count the one-delta-per-tick guard keys on — deliberately not `now()`, which an embedder may pause or replay), `boundViewpoint()`, `boundBackground()`, `boundNavigationInfo()`, `viewMatrix()`, and `cameraWorldPosition()`. See [Execution context](execution-context.md).

## Key files

| File | Role |
|---|---|
| `runtime/extract/SceneExtractor.hpp` | Extractor interface for snapshots, deltas and scene queries |
| `runtime/extract/SceneExtractor.cpp` | Snapshot traversal, path interning, reverse indices and mesh publication |
| `runtime/extract/SceneExtractorDelta.cpp` | Dirty field classification and incremental render item updates |
| `runtime/extract/SceneExtractorScopedUpdates.cpp` | Selection changes and scoped updates to Inline subtrees |
| `runtime/extract/SceneExtractorQueries.cpp` | Scene queries for cameras, lights, fog, backgrounds and rendered textures |
| `runtime/extract/scene_extractor/SceneExtractorDetail.hpp` | Private walk state and dependency tables |
| `runtime/extract/scene_extractor/SkinBindings.hpp`, `runtime/extract/SkinBindings.cpp` | Compiled HAnim skin bindings, their pose versions and the nodes that change them |
| `runtime/extract/scene_extractor/GeometryVersions.hpp`, `runtime/extract/GeometryVersions.cpp` | Content versions that keep each `GeomId` unique for the extractor's lifetime |
| `runtime/extract/scene_extractor/PublishedViewState.hpp`, `runtime/extract/PublishedViewState.cpp` | The camera, background and fog values last handed out, for the changed flags and the background revision |
| `runtime/extract/scene_extractor/BaseUrls.hpp`, `runtime/extract/BaseUrls.cpp` | The base URL each node's relative asset references resolve against |
| `runtime/extract/scene_extractor/SceneTextures.hpp`, `runtime/extract/SceneTextures.cpp` | The host's texture resolvers, decoded surfaces, `autoRefresh` retirement and pending load reports |
| `runtime/extract/scene_extractor/MeshBoxes.hpp`, `runtime/extract/MeshBoxes.cpp` | Local boxes of shared meshes for `localBounds()` and `sceneWorldBounds()` |
| `runtime/extract/scene_extractor/PlacementVisibility.hpp`, `runtime/extract/PlacementVisibility.cpp` | World bounds and batched frustum tests behind `visiblePlacements()` |
| `runtime/extract/scene_extractor/MeshCache.hpp`, `runtime/extract/MeshCache.cpp` | Raw, displaced and texture-baked meshes, and the glyph atlases that Text meshes use |
| `runtime/extract/RenderPlacement.hpp` | The per-path `RenderItem` and scope queries for lights and projectors |
| `runtime/geometry/MeshBuilder.cpp` | Geometry-node → `MeshData` in the node's local frame; handles all composed, lattice, analytic, line, and point types, and the point mesh of a GaussianSplats node |
| `runtime/extract/GltfWriter.hpp`, `.cpp` | `writeGlb`: render items → binary glTF 2.0 (see [glTF export](gltf-export.md)) |
| `runtime/geometry/PackedMesh.hpp` | Binary slab descriptor for embedder-supplied geometry (glTF-accessor-compatible layout) |
| `runtime/geometry/PackedMeshView.hpp` | Validation and read-only CPU access for packed geometry |
| `runtime/geometry/RenderItem.hpp` | Full descriptor contract including textures, materials, shader field bindings, lighting, backgrounds, fog, layers, clip planes and `RenderDelta` |
| `runtime/geometry/RenderItemRefs.hpp` | Path keys, placement and geometry IDs, and shared mesh handles for traversal and picking |
| `runtime/geometry/RenderItemMesh.hpp` | `MeshData` vertex streams, indices, topology, glyph atlas and splat data |
| `runtime/geometry/RenderItemView.hpp` | `CameraDesc`, viewport fractions, pixel regions and camera rays for [layout and picking](layering.md) |
| `runtime/geometry/RenderItemShader.hpp` | Shader stages and the program descriptor used by stage validation |
| `runtime/geometry/RenderItem.cpp` | Path hashing, material copying, descriptor comparisons, lighting, projection and viewport calculations |
| `runtime/extract/CameraFit.hpp` | Projection and framing over `CameraDesc`: `verticalFov`, `perspective`, `projection`, `lookAt`, `fitClipPlanes`, `fitCamera` (see [Camera data](#camera-data)) |
| `runtime/events/TextureExtract.hpp`, `runtime/events/TextureExtract.cpp` | Texture references, sampler state, coordinate transforms and pixel resolution (see [Texture extraction](extract-textures.md)) |
| `runtime/extract/MaterialSystem.hpp`, `runtime/extract/MaterialSystem.cpp` | Appearance → `MaterialDesc` mapping (see [Texture extraction](extract-textures.md)) |
| `runtime/extract/LightSystem.hpp`, `runtime/extract/LightSystem.cpp` | World-resolved `LightDesc` collection (see [Texture extraction](extract-textures.md)) |
| `runtime/extract/scene_extractor/LightScopes.hpp`, `runtime/extract/LightScopes.cpp` | Finds the lights of a placement (`lightsOf`) by scope path, so a snapshot does not test every light against every placement. Same answer as `lightApplies` |
| `runtime/events/ShaderExtract.hpp`, `runtime/events/ShaderExtract.cpp` | [Shader selection and program assembly](shaders.md) |
| `runtime/extract/ShaderDataUrl.cpp` | Data URL decoding shared by shaders and mesh import |
| `runtime/extract/LocalFogSystem.hpp` | Enabled `LocalFogDesc` collection, each scoped to its enclosing grouping placement path (§24.4.4) |
| `runtime/geometry/Topology.hpp` | `Topology` enum: `Triangles`, `Lines`, `Points` (see [Topology](extract-topology.md)) |
| `runtime/geometry/ConstrainedTriangulation.hpp` | 2D constrained mesh over a boundary, oriented contours, and a sampling grid (see [NURBS](extract-geometry.md#nurbs)) |
| `runtime/geometry/Splats.hpp`, `SplatProjection.hpp`, `SplatLod.hpp` | X3D 4.1 GaussianSplats: `SplatData` on a placement's point mesh, and `projectSplats` and `selectSplats` for renderers (see [Gaussian splats](extract-splats.md)) |
| `runtime/geometry/Particles.hpp`, `runtime/geometry/Particles.cpp` | §40 particles: `ParticleDesc` on a ParticleSystem placement, `ParticleFrame`, and `particleMesh` (see [Particle systems](particles.md)) |
| `runtime/extract/Volume.hpp`, `runtime/extract/VolumeTrace.hpp`, `runtime/extract/VolumeTrace.cpp` | §41 volume placements carry a `VolumeDesc` that `traceVolume` evaluates (see [Volume rendering](extract-volume.md)) |
| `runtime/geometry/NurbsEval.hpp`, `runtime/geometry/NurbsEval.cpp` | Node-free NURBS math unit (`x3d::runtime::extract::nurbs`): Cox–de Boor basis, rational (weighted) curve/surface eval, periodic/closed handling, analytic curve tangents and surface normals — plain arrays, no X3D-node dependency (see [NURBS](extract-geometry.md#nurbs)) |

## Related

- [ADR-0015: Extraction pull per path](../../explanation/decisions/0015-extraction-pull-per-path.md)
- [ADR-0037: Graph-walk traversal budget](../../explanation/decisions/0037-graph-walk-traversal-budget.md)
- [ADR-0001: Ext Firewall](../../explanation/decisions/0001-ext-firewall.md)
- [ADR-0040: NURBS tessellation first-party](../../explanation/decisions/0040-nurbs-tessellation-first-party.md)
- [Extraction delta contracts](extract-deltas.md)
- [Geometry extraction](extract-geometry.md)
- [glTF export](gltf-export.md)
- [Texture extraction](extract-textures.md)
- [Text extraction](extract-text.md)
- [Topology classification](extract-topology.md)
- [Dirty/bounds/transform](dirty-bounds-transform.md)
- [Execution context](execution-context.md)
- [Ext firewall](ext-firewall.md)
- [Architecture](../../explanation/architecture.md)
