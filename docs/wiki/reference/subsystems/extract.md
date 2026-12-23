---
title: Extraction pipeline
summary: SceneExtractor → MeshBuilder → PackedMesh + RenderItem — the pull-based geometry extraction seam for renderers.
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

- The extraction pipeline converts a live X3D scene graph into
  renderer-consumable descriptors without coupling the SDK to any graphics
  API.
- It owns the boundary between the scene-graph runtime and every downstream
  renderer (PoC, CAVE consumer, or any other consumer).
- Text layout output fields are updated during extraction; render data is
  returned through descriptors.
- Every output lives in side tables keyed on `const X3DNode*` or dense integer
  handles.

## Purpose

The pipeline answers one question per frame: "given the current scene graph state, what needs to be drawn, and how has that changed since last frame?" It produces flat, POD-only descriptors (`RenderItem`, `MeshData`, `MaterialDesc`, `LightDesc`, `CameraDesc`, `BackgroundDesc`) that a renderer can consume without parsing X3D nodes directly.

## Behavior

- The split between a full snapshot (frame 0 and scene-reload) and an
  incremental `delta()` keeps geometry, material, and TRS refreshes
  proportional to the affected items.
- Within one view, Switch and LOD selection changes preserve unaffected
  [placement IDs](extract-deltas.md#placement-identity) and mesh caches.
- Inline batches and added or removed children can use the same scoped walk
  ([structural deltas](extract-deltas.md#structural-deltas)). Other
  structural edits and changes to cached item descriptors replace the
  baseline.
- An advancing `delta()` re-collects the light list that items index, and
  re-tags live items, only when the published list changed or a light node
  was written; `lightsChanged` is set only when the published list differs.
- The eye position and up vector are read once per `fullSnapshot()` or
  `delta()` pass, not once per Switch, LOD or Billboard.

## Placement visibility

`SceneExtractor::visiblePlacements` fills a span of 16-bit masks indexed by
placement ID. Allocate `itemCount()` entries. Each bit corresponds to one of
up to sixteen [`ViewVolume`](system-viewdependent.md#multiple-views) records,
each with its own matrix, depth range and pixel size; the eye is unused. A view
without a size keeps every point, line and splat placement. The extractor caches local bounds and
splat radii by immutable mesh identity across queries and deltas. The first query
builds world bounds. For ordinary triangle placements, each block keeps a copy
of the local bounds and a weak mesh reference. When the address and ownership
still match, a transform update only recomputes the world bounds and refits
the block. Later queries refresh added, transformed, remeshed
and pose-changed placements, retire removed IDs and refit affected blocks.
Material changes refresh shader and screen-size exceptions. Particle bounds
refresh on the first query each tick, as do skin bounds if the query precedes
the delta. A skinned placement is bounded without skinning it: each joint's bind-pose box goes through its palette matrix (a blended vertex lies inside their union), grown by the Humanoid and Joint displacer offsets. The box can be looser than the deformed mesh, never tighter; a non-finite pose or bind value falls back to skinning. A full snapshot clears the cache. All calls on one extractor, including const queries, belong to
the same thread. The query leaves
the delta baseline intact. [ADR-0123](../../explanation/decisions/0123-placement-visibility.md)
defines conservative expansion and the CAVE path.

The SDK exposes `Frustum`, `reverseProjection`, `offAxisView`,
`offAxisProjection` and `reverseOffAxisProjection` through `x3d/extract.hpp`.

## Structural deltas

The extractor can scope a batch of Inline mounts or unloads, one Inline
URL replacement or an edit of a Group's or Transform's children. Other node-reference
edits, `visible` changes and topology revisions replace the baseline.
For eligibility and what a replacement delta resets, see
[Extraction delta contracts](extract-deltas.md#structural-deltas).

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

## Interfaces and seams

### Exposed interface

`runtime/geometry/RenderItem.hpp` exposes all the descriptors and `RenderDelta`.
Include it to construct a `ShaderProgramDesc` or read its `ShaderFieldBinding` entries.
`runtime/extract/RenderPlacement.hpp` defines the `RenderItem` that ties those
descriptors to one scene path. `runtime/extract/SceneExtractor.hpp` exposes
the extractor that produces them.

```cpp
namespace x3d::runtime::extract {

// Construct once per scene.
SceneExtractor ex(ctx, scene, meshOptions, textureResolver);

// Frame 0 (or scene reload): full walk, every item in delta.added.
RenderDelta d0 = ex.fullSnapshot();

// Subsequent frames: incremental; reads ctx.dirtyTracker() exactly once.
RenderDelta dn = ex.delta(); // unindexed feed for the tracked viewer.

// Item access by dense handle.
const RenderItem &it = ex.item(id); // id in delta.added / updatedTransform / etc.
std::size_t n        = ex.itemCount();

// Scene-level read-outs (recomputed per call). camera(layer), fog(layer) and
// background(layer) flag *Changed against the previous call for that layer.
CameraDesc    cam  = ex.camera();
BackgroundDesc bg  = ex.background(); // sky/ground gradient + six panorama face TextureRefs
                                      // (Background *Url / TextureBackground *Texture) + transparency.
                                      // currentBackground() reads without consuming backgroundChanged.
                                      // Url faces arrive resolved through the TextureResolver.
                                      // node, orientation and revision: see "Bound background value".
FogDesc       fog  = ex.fog(); // bound Fog (§24.4.2); visibilityRange world-scaled, 0 = off.
int           lf   = it.localFog; // §24.4.4: nearest in-scope LocalFog index, or -1.
const std::vector<LocalFogDesc>& localFogs = ex.snapshotLocalFogs(); // resolve lf here.
std::vector<LightDesc> lights = ex.lights(); // fresh collect of the main scene; or:
const std::vector<LightDesc>& snapLights = ex.snapshotLights(); // refreshed by snapshots, selection walks, and advancing delta() in lit scenes
std::shared_ptr<const LightFrame> frame = ex.lightFrame(); // lights + deduplicated per-placement sets, revisioned

// §18.4.7 RenderedTexture scenes, nested first: camera, Background, Fog,
// this tick's draw/output decision. Their items carry renderedTexture.
std::vector<RenderedTextureDesc> rendered = ex.renderedTextures();
std::vector<LightDesc> textureLights = ex.lights(rendered.front().node);

// X3D 4.1 FontLibrary nodes for the host's font backend; after its fonts
// change, lay every Text out again on the next delta().
std::vector<FontLibraryDesc> fontLibs = ex.fontLibraries();
ex.invalidateText();

// World-bounds of the main scene (per-path-correct, not first-path-only),
// with a particle system's GEOMETRY template but not its live particles.
Aabb bounds = ex.sceneWorldBounds();
// One placement's box in its mesh's own frame, computed once per shared mesh.
Aabb box = ex.localBounds(id);

// §10.3.1 bboxDisplay: one box per flagged placement that has emitted geometry,
// in the node's frame (world maps it out); authored bboxSize wins, otherwise
// the box covers the emitted meshes below the placement.
std::vector<BoundingBoxDisplayDesc> boxes = ex.boundingBoxDisplays();
// §28.4.4-6: ReceiverPdu/SignalPdu/TransmitterPdu placements whose whichGeometry
// is not -1, for the host's visualization (0 text trace, 1 default geometry).
std::vector<DisPduVisualDesc> pdus = ex.disPduVisuals();

// Coverage counts and the latest typed refusal per node.
const std::map<std::string,int>& gaps   = ex.skippedGeometryCounts();
const std::map<std::string,int>& failed = ex.failedGeometryCounts();
const auto& diagnostics = ex.geometryDiagnostics();

// DoS signal (#21): true if this walk hit MeshBuildOptions.maxWalkVisits and
// stopped early — the RenderDelta is then a PARTIAL view of a pathologically
// wide (acyclic "doubling DAG") scene. See ADR-0037.
bool partial = ex.budgetExceeded();
// Geometry nodes dropped for MeshBuildOptions::maxMeshVertices in that walk.
std::size_t tooLarge = ex.droppedForSize();
// Either one sets RenderDelta::truncated on the returned delta.

} // namespace x3d::runtime::extract
```

- The walk is bounded by a per-snapshot `WalkBudget`
  (`runtime/RecursionLimits.hpp`, default `kMaxGraphWalkVisits` = 1'000'000,
  overridable via `MeshBuildOptions.maxWalkVisits`). Light collection, LocalFog
  collection and the geometry walk each get their own budget of that size, so
  a wide flat scene cannot spend the geometry walk's visits.
- Visits per node: each walk spends one visit per node on each placement path
  it enters, so a scene of N nodes, each placed once, needs N visits per walk
  (a Transform, Shape and Box placement is three).
- A full snapshot reads live fields even when the session has just been
  created. For a simple Shape with a Box, Cone, Cylinder or Sphere and
  either no Appearance or a plain Phong Material, it can read the typed
  fields and register dependencies directly, including inside a loaded
  Inline. Each child still spends its visit in field order and records
  the incoming transform.
- `RenderDelta::truncated` is set when any of those walks hit its cap or a
  geometry was dropped for `MeshBuildOptions::maxMeshVertices` (default
  64,000,000 positions). ElevationGrid, GeoElevationGrid, Extrusion and
  [validated triangle lists](extract-geometry.md#triangular-indexedfacesets)
  are checked before tessellation. Other geometries are checked after it. The
  field-based estimate saturates, so grid dimensions whose product would wrap
  `size_t` are still over the cap.
- Other per-input bounds, each taken without throwing:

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
- `MeshBuildOptions::budget` (`x3d::Budget`) is checked on every node visit;
  a set cancel flag or a passed deadline throws `OperationCancelled` from
  `fullSnapshot()`/`delta()`. Call `fullSnapshot()` afterwards to re-baseline
  (ADR-0099).
- An acyclic graph that fans out to `2^depth` distinct paths emits one
  RenderItem per path (intentional for USE-instancing) — the budget caps the
  node-visits and `budgetExceeded()` flags a partial result. A child listed
  twice under one parent is one path and is walked once
  ([placement identity](extract-deltas.md#placement-identity)).
- See
  [ADR-0037](../../explanation/decisions/0037-graph-walk-traversal-budget.md).
- The walk enters the node fields that place content
  ([Scene edges](scene-graph.md#scene-edges)). A ParticleSystem is one item and
  its emitter, physics and template are not walked.
- §37 collision geometry under a RigidBodyCollection or a CollisionSensor's
  `collider` is not walked (§37.4.11). With
  `MeshBuildOptions::emitCollisionProxies` it is, and those items carry
  `role == RenderItem::Role::CollisionProxy`; every other item is
  `Role::Visual`, including a CollidableShape placed in the transformation
  hierarchy (§37.4.3).

`RenderDelta` is the single authoritative change channel:

```cpp
struct RenderDelta {
  std::vector<RenderItemId> added;
  std::vector<RenderItemId> removed;
  std::vector<RenderItemId> updatedTransform;
  std::vector<RenderItemId> updatedGeometry;
  std::vector<RenderItemId> updatedSkinPose;
  std::vector<RenderItemId> updatedMaterial;
  bool cameraChanged    = false;
  bool backgroundChanged = false;
  bool lightsChanged    = false;
  bool fogChanged       = false;
  bool truncated        = false;
  std::optional<ReplacementReason> replacement; // why every ID was replaced
};
```

- `lightsChanged` is false when the world-resolved `LightDesc` list is
  unchanged.
- The light walk visits only nodes on a path to a light, which the scene census
  finds once per topology change and a scoped edit updates. A moving light
  costs its own paths and a re-tag of the live items. The census keeps the
  paths to EnvironmentLights and texture projectors in the same way, for
  `environmentLights()`, `generatedCubeMaps()` and `projectors()`. While the
  scene topology has changed and no snapshot or delta has read it, these calls
  walk the whole scene.
- No delta flag covers projectors and EnvironmentLights.
  `projectedLightRevisions()` compares both lists with those of its last call
  and counts the changes, so a host reads a list again only after its counter
  moves. The two `Bindings` counters stand still while only values such as a
  position or an intensity change.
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
  light sits below a Switch or LOD, or the eye moved while a light sits under a
  Billboard. Unrelated animation, and head motion with no light under a
  Billboard, leave it false.
- Full snapshots initialize the consumer with `lightsChanged=true`; structural
  replacement deltas compare with the previous published list.
- `cameraChanged` and `fogChanged` are set when the navigation layer's
  `CameraDesc` or `FogDesc` value differs from the one the previous delta or
  snapshot saw. `backgroundChanged` is set when the bound background value's
  revision moves since the last delta. All three are true on `fullSnapshot()`;
  selection walks and structural replacement deltas compare them like any
  other delta. A replacement or selection walk also sets `fogChanged` when the
  `snapshotLocalFogs()` list changed.
- `snapshotLights()` is refreshed by full snapshots, whole-scene selection
  walks and every `delta()` that sets `lightsChanged`, and live items are
  re-tagged against it.
- `snapshotLocalFogs()` refreshes on full snapshots and selection walks.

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

### Camera data

`CameraDesc` carries the view matrix, the min-dimension `fieldOfView` (or the
OrthoViewpoint `orthoFieldOfView`), and the clip planes. `ctx.viewpoints(layer)`
lists the layer's viewpoints.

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
| `orientation` | Its world rotation (translation, scale and shear removed; §24.2.1). A USE'd bindable node resolves through its first scene-graph path |
| Colours, angles, `transparency` | As authored |
| Six faces | `TextureRef`s with the source base; Url faces resolved through the configured texture callbacks. Pending and Failed stay visible in `resolvedPixels.status`, and the authored URL list keeps its fallback order |
| `revision` | Advances when any of the above changes, including binding, a rotation-only ancestor edit, or a face turning Ready; equal revisions mean equal values |
| `backgroundChanged` | The revision differs from the one the previous `background()` call returned |

### RenderItem fields

`RenderItem` (stored inside `SceneExtractor`, accessed via `item(id)`) carries:

- `path` (`PathKey`) — full root-to-leaf node pointer chain; the per-path identity.
- `worldTransform` (`Mat4`) — the world matrix for this placement's path.
- `geometry` (`GeomId`) — `{node*, contentVersion}`; equal GeomIds share identical GPU geometry. `contentVersion` is opaque: baked/deformed variants of the same node receive distinct values, as do revised payloads. It is not a field-write counter. Versions never repeat for the extractor's lifetime; a full baseline moves every geometry to a new one ([geometry content identity](extract-deltas.md#geometry-content-identity)).
- `geometry_ext` (`Geometry`) selects the mesh representation. Test
  `item.geometry_ext.is_packed()` first. If true, use `item.geometry_ext.packed`
  (`PackedMeshRef` = `shared_ptr<const PackedMesh>`, non-null; every placement
  of one external geometry node shares it). Otherwise, use `item.mesh`. Distinct
  geometry nodes with equal content may hand out the same `item.mesh`
  ([geometry content identity](extract-deltas.md#geometry-content-identity)).
- `material` (`MaterialDesc`) — full Phong/Physical/Unlit descriptor with textures,
  the Appearance's line, point and fill properties, and `acoustic`: the §12.4.1
  AcousticProperties (`enabled`, `absorption`, `diffuse`, `refraction`,
  `specular`, `description`), absent without one. With the placement's world
  transform and mesh, it gives a host acoustic engine its surfaces.
- `mesh` (`MeshRef` = `shared_ptr<const MeshData>`) holds the immutable
  local-frame AoS mesh, shared across placements of one `GeomId`. A packed
  item points at a non-null `emptyMeshRef()` for compatibility, as covered by
  `external_geom_seam_test.cpp`. A content change builds a new mesh and bumps
  `GeomId::contentVersion`. [ADR-0045](../../explanation/decisions/0045-shared-mesh-instancing.md)
  For a [triangular IndexedFaceSet](extract-geometry.md#triangular-indexedfacesets)
  with pending crease smoothing, the first read or texture bake generates
  normals and default texture coordinates from the frozen snapshot.
  All USE placements of the raw mesh share the resulting handle. A host
  reading every placement should include that access in its load and
  memory measurements.
  See [ADR-0115](../../explanation/decisions/0115-session-load.md).
- `lights` — indices into `snapshotLights()` for lights whose scope covers this placement.
  When `lightsChanged` is set, re-read the cache and each placement's `lightsOf()`
  indices together.
- `LightSystem` collects only lights reached through the same selected `Switch` child or distance-selected `LOD` level as geometry. It resolves locations and directions per path and scales PointLight/SpotLight radius through ancestor transforms (§17.4.2–3).
- `localFog` indexes the nearest enabled LocalFog in `snapshotLocalFogs()`.
  A value of `-1` selects the bound Fog. The scope path is the chain of
  scene-node pointers to the enclosing group. The longest matching prefix of
  the item's path wins, so each USE placement has its own world-space range.
  An empty path covers the scene. For equal scopes, the last scoped fog or
  the first root fog wins. `scopeRoot` identifies the group, and
  `scopePath` distinguishes its placements. These pointers borrow the scene
  nodes for the lifetime of the snapshot.
- `clipPlanes` (`ClipPlaneList`) — the enabled `ClipPlane` nodes (§11.4.1) in scope for this placement, resolved to world space (a plane's half-space is invariant, so a consumer maps it into its own frame — e.g. eye space — as needed). A `ClipPlane` affects the *following siblings and their subtrees* within its parent grouping node, threaded down the walk as scoped state. Fixed capacity — `ClipPlaneList::kMaxClipPlanes = 6` (the Annex F.5 minimum); planes beyond the sixth are dropped. `enabled=false` planes are ignored, and so is a plane under a singular (zero-scale) frame, which has no world image.
- `beyondVisibilityLimit` — hint: item origin is past `Viewpoint.farDistance` / `NavigationInfo.visibilityLimit`.
- `volume` (`shared_ptr<const VolumeDesc>`) — set only on a VolumeData, IsoSurfaceVolumeData or SegmentedVolumeData placement, whose `mesh` is the box of its dimensions: the data kind, resolved textures and render style tree ([Volume rendering](extract-volume.md)).
- `particles` (`optional<ParticleDesc>`) — set only on a ParticleSystem placement: the system node and its `geometryType`. The live particles are read each frame with `particleFrame(id)` or `particleMesh(id, cameraRight, cameraUp)`; `mesh` is the `geometry` template for GEOMETRY and empty otherwise ([Particle systems](particles.md)).
- `renderedTexture` — the RenderedTexture whose `children` hold this placement (its path starts with that node), or null for the main scene. Draw these only into that texture ([Textures](extract-textures.md), RenderedTexture).
- `role` — `Visual`, or `CollisionProxy` for §37 collision geometry emitted with `MeshBuildOptions::emitCollisionProxies`.
- `castShadow` — `X3DShapeNode.castShadow` (X3D default `true`); whether this shape occludes light. The extractor carries this flag; the CPU consumer applies it in [shadow maps](../../explanation/decisions/0113-reference-shadow-maps.md) and the GL PoC in its per-light depth maps (`shaders/shadow.glsl`, `shadow_gl_test.py`). The shadow-visibility query (technique-defined per §17) is a consumer/seam concern (see [ADR-0028](../../explanation/decisions/0028-shadow-visibility-seam.md)).

### Seam points

- `MeshBuildOptions` configures tessellation density, font metrics, and the optional external geometry resolver. Geospatial conversion uses the execution context's retained `GeoProjection`; the extractor has no separate projection override. See [geospatial ownership](geospatial.md#world-ownership-and-migration).

- `TextureResolver` (embedder-configured) — supplied at `SceneExtractor` construction; the SDK never decodes image bytes. The resolver is called per `TextureRef` with `Source::Url`; its result is threaded onto `TextureRef::resolvedPixels`. Default is `makeNullTextureResolver()` (always `Failed`; PoC white-fallback). See [Texture extraction](extract-textures.md).

- External geometry resolution handles nodes outside the built-in mesh builder.
  `SceneExtractor` passes the authoring base and configured resource callback
  to the contextual resolver. It publishes a packed item for a valid Ready
  result and exposes refusal diagnostics alongside skip and failure counts.
  [External geometry contract](extract-geometry.md#external-geometry)

- `X3DExecutionContext` (runtime dependency) — provides `dirtyTracker()` (the `DirtyTracker` read by `delta()`), `tickGeneration()` (the monotonic advance count the one-delta-per-tick guard keys on — deliberately not `now()`, which an embedder may pause or replay), `boundViewpoint()`, `boundBackground()`, `boundNavigationInfo()`, `viewMatrix()`, and `cameraWorldPosition()`. See [Execution context](execution-context.md).

- `DirtyTracker` supplies the current tick's nodes and flags in first-write order. Local and world transform flags update placement matrices. `DirtyField` refreshes geometry or material dependencies. Structural dirtiness takes a scoped walk for eligible Inline and child edits and otherwise replaces the baseline ([structural deltas](extract-deltas.md#structural-deltas)). See [Dirty/bounds/transform](dirty-bounds-transform.md).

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

### Threading contract

Single-threaded producer+consumer. The mutable interning caches (`items_`, `index_`, the three `DepMap` reverse indices, `entryMatrix_`) are not safe to share across threads. This is a stated seam invariant.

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

## Split-out pages

| Page | Contents |
|---|---|
| [Extraction delta contracts](extract-deltas.md) | Update cost, content identity, view-dependent placements, structural deltas (scoped and replacement), scoped render-state replacement, visibility hints, geometry liveness |
| [Geometry extraction](extract-geometry.md) | `buildLocalMesh`, the geometry types handled, NURBS |
| [glTF export](gltf-export.md) | `writeGlb` and what it writes |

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
