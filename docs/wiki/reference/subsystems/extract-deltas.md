---
title: Extraction delta contracts
summary: "What each kind of scene change costs and reports through RenderDelta."
tags: [subsystem, extract, render-delta]
updated: 2026-12-27
related:
  - extract.md
  - ../native-host-contract.md
  - ../../explanation/decisions/0069-selection-deltas-and-cheap-ticks.md
---

# Extraction delta contracts

The API these contracts describe is in [Extraction pipeline](extract.md); the
host-side rules are in the [native host contract](../native-host-contract.md).
Selection deltas are decided in
[ADR-0069](../../explanation/decisions/0069-selection-deltas-and-cheap-ticks.md).

## Scalar material update cost

- A scalar appearance-subtree edit refreshes each affected placement once per
  tick, even when several of its source nodes are dirty.
- It retains the reverse dependency index: only SFNode/MFNode replacements can
  change those edges, and those take a [structural delta](#structural-deltas).
- This avoids rescanning a shared material's N-element placement vector once
  for each of N placements.
- The performance regression uses a counted, non-rendered metadata child to
  prove scalar refresh does not walk unchanged dependency subtrees; structural
  replacement and subsequent scalar writes remain covered.

## Geometry content identity

- A host cache keyed by `GeomId` can upload each immutable AoS payload once.
- The extractor interns payload variants within each geometry owner: identical
  TextureTransform parameters share their cached mesh and key; different baked
  UVs or HAnimSegment deformation produce distinct content versions.
- The bake cache includes the raw deformation payload as an input, so equal
  texture transforms do not collapse different Segment positions.
- Geometry invalidation evicts that owner's current payload lookup, then
  assigns fresh content identities.
- Geometry nodes with equal content (PROTO instances, Inline copies) share one
  mesh, and copies under equal TextureTransforms share its bake. This holds in
  a snapshot, for a late Inline or a newly selected Switch or LOD branch, and
  for a geometry that `delta()` rebuilds after a write. `GeomId` stays per
  node, and a write rebuilds only the written node's mesh, so copies diverge
  and can later share again.
- `GeometryContent.hpp` hashes the fields of the node and its attribute nodes
  and compares them bit for bit on a hash hit. DEF names, metadata, `class`,
  `id` and `style` attributes do not count.

| Geometry | Shared by content |
|---|---|
| Polygonal, `ElevationGrid`, `Extrusion`, line and point sets | Yes, with standard attribute nodes |
| `Box`, `Sphere`, `Cone`, `Cylinder` | Yes |
| `Text` | Yes, once the host has every glyph. The mesh cache indexes equal labels by [font scope](system-font-metrics.md#fontlibrary-x3d-41) so a lookup only compares labels in the same scope. |
| 2D, NURBS, geospatial geometry, `GaussianSplats` | Yes |
| A surface in a `NurbsSet` | No: it is tessellated with its neighbours |
| Geometry displaced by an HAnimSegment or HAnimSite | No: one mesh per owner |
| Volume data boxes, extension and external geometry | No |

- Versions are never reused for the extractor's lifetime, even when only one
  Segment's placement changes.
- A full baseline (`fullSnapshot()` or a replacement delta) rebuilds every mesh
  and moves each geometry to a version it has not had before; it does not reset
  the counter, so an old `GeomId` never names a different mesh.
- A geometry node that leaves the scene drops its counter; any node later
  allocated at that address starts above that node's last version.
- Exhausting a node's uint32 identity space throws rather than aliasing an old
  resource.
- Consumer-cache and shared-Segment regressions verify actual mesh bytes, not
  just distinct CPU pointers.

## View-dependent placements

- `delta()` checks recorded LOD selections in each placement's current world
  frame, including selections whose branch emits no mesh. For each LOD under
  ordinary Groups or Transforms, the extractor reuses its inverse placement
  matrix across viewer motion. It still reads the current eye, ranges, centers
  and children. Transform edits invalidate the matrices. A Switch reads only
  its `whichChoice`. Nested selectors and view-dependent ancestors use the full
  path calculation, without costing the other LODs their cached matrices.
- Switch and LOD selection changes re-walk only the switched placements'
  subtrees, retaining path IDs and immutable mesh caches. A scene with
  RenderedTextures, ClipPlanes, layout nodes, H-Anim nodes or DIS PDU visuals
  uses a bounded active-scene walk instead, as does a choice that holds a
  LocalFog or changes the LocalFog list, and
  `MeshBuildOptions::scopedSelectionRefresh = false`.
- A choice that holds a light is re-walked alone. The
  [light list](#lights-that-come-and-go) follows it.
- The add/remove lists contain the active-set difference; unaffected
  placements retain their IDs and mesh references.
- Dependencies are rebuilt for active paths, so nested selections and DEF/USE
  placements remain independent.
- `cameraChanged`, `fogChanged` and `backgroundChanged` on a selection tick
  compare against the previous delta, like any other tick.
- Deselected geometry keeps its raw mesh cache as *dormant*, with its own
  source index: a `DirtyField` on the geometry or a direct source node evicts
  it and advances its content version, so later reactivation reads current
  fields.
- An unedited level comes back with the same `GeomId` and mesh reference, so a
  viewer sitting on an LOD range boundary does not rebuild or re-upload on
  each crossing.
- HAnimSegment-displaced variants are still evicted on deselection.
- LocalFog index changes republish only records whose indices change;
  surviving external packed items receive geometry updates because the
  resolver is called again.
- The active-scene walk also re-derives every surviving record's material, textures, shader
  and skin binding: a record whose payload differs (for example, a texture
  that finished resolving) is listed in `updatedMaterial` (`updatedSkinPose`
  for the skin binding).
- See
  [ADR-0069](../../explanation/decisions/0069-selection-deltas-and-cheap-ticks.md).
- The node-level `level_changed` event alone cannot represent all USE
  placements.
- Billboard descendants recompute their per-path transforms from the current
  selected eye, up vector and authored ancestor transforms.
- A camera-only change emits `updatedTransform` only when the resulting matrix
  changes and retains immutable mesh payloads.
- No-motion ticks do not add Billboard transform updates.
- Geometry that becomes nonempty again also recomputes its current path frame
  before its addition is published, including tracked motion while it was
  absent.
- Regression: `runtime/extract/tests/scene_extractor_view_delta_test.cpp`.

## Structural deltas

A structural tick is one with `DirtyChildren` (node reference edits, Inline
loads and unloads, `visible` changes, `LayerSet.order` edits), a scalar
`HAnimHumanoid` configuration edit, or a topology revision that may affect placements. The
extractor checks the whole edit against its last topology revision in
`SceneExtractor::Impl::refreshStructureScoped`. If any site fails a check,
the extractor takes one replacement snapshot for the whole scene.

`CollisionSensor.contacts`, `CollisionSensor.intersections` and pick results
can change on every tick without changing any placement. The extractor checks
the structure log since its baseline. These reports alone leave the baseline
intact. Their ROUTEs still fire, and the destination of each write can change
the render feed. A change to `GeoLOD.children` still changes the displayed
tiles. If the log has lost the baseline revision, the structural check runs.

### Scoped structural deltas

Apply `removed` before `added`. A URL swap can reuse a departing item's
dense ID. Surviving placements retain their IDs, mesh references and
geometry versions unless their own inputs change. Independent scalar
updates still appear in their usual buckets.

| Edit | Scoped result |
|---|---|
| Inline mounts | Add the visible placements of each arriving document in mount order, using each site's current transform and light membership. |
| Inline unloads | Remove each site's live placements and forget its inactive choices and transform dependencies before reusing IDs. |
| Inline URL change | Remove the old placements and add the replacement. A pending load can deliver the additions on a later tick. |
| A Group's or Transform's children, through `addChildren`, `removeChildren` or `children`, and the scene's root nodes | Remove the placements of the members that left and add those of the new members, wherever they stand in the list. The other members stay live. Several edits of one list between two ticks count as one. PROTO instances can come and go like other nodes. A node that moves, or edits of two lists in one tick, give a [replacement](#replacement-deltas). |
| Switch or LOD selection | Remove the outgoing choice and add the incoming choice per placement. Unedited dormant meshes keep their content identities. |

A batch can cover up to 128 distinct, non-overlapping Inline sites in one
tick. All mounts must share one topology revision. Batched unloads must
occupy consecutive revisions, retire at least one node each and retire at
most `kMaxGraphWalkVisits` nodes in total. All arriving documents share
one verification budget. The scoped walk uses the remaining snapshot visits.

#### Lights that come and go

A light can arrive or leave with any scoped edit or selection, alone or beside
geometry. Placements hold indices into the light list, so those can change for
every item while no item is added, removed or updated:

- `lightsChanged` is set. Read `snapshotLights()` and `lightsOf()` again for
  every live placement, or take the new `lightFrame()`. A light's `on` field
  and a moved light work the same way.
- The cost is a walk of the paths to lights and a re-tag of the live items.
  No mesh or material is read again.
- A light that only moves or changes a value such as `color` keeps every
  placement's indices, so its cost is the walk alone. The new `lightFrame()`
  has the same `sets` and `setOf`.

The extractor takes a replacement snapshot for an Inline or child edit
under any of the following conditions.

| Condition | Cases |
|---|---|
| Incomplete or mixed edit | An unmatched topology revision, a revision in the same tick as the last pull, a missed dirty tick, mixed mounts and unloads except for one same-site URL replacement, other node-reference writes, visibility changes, layer order changes or a concurrent selection change. |
| Ambiguous placement | An unknown, inactive or shared parent, a missing root or child edge, a path outside ordinary Group and Transform ancestry, a geometry dependency, a reordered child list, a member that leaves and returns, an edit or batch that reuses a node placed before, a node shared across arriving documents, an unloaded node still reachable elsewhere, or a removed branch that holds a node still placed elsewhere. Shapes on either side can share an appearance or a geometry with the rest of the scene. |
| Additional document scopes | A substituted InlineGeometry anywhere in the scene; an arriving PROTO instance whose body nodes beside the first one hold a light, a TextureProjector or an Inline; a nested Inline in the arriving or departing branch. |
| Scene-wide or ordered state | A Fog or LocalFog, LayerSet, GeoLOD, ClipPlane, layout or screen nodes, H-Anim, DIS PDU visuals, RenderedTexture, GeneratedCubeMapTexture or NurbsSet in either census. |
| Fonts | A FontLibrary that arrives or leaves can affect Text anywhere. This includes a font in the source file of the last InlineGeometry removed. Unchanged Text and FontLibrary nodes allow a scoped result without asking the host for those glyphs again. |
| Other replacement dependencies | A field marked `DirtyField` in the arriving graph, a finite visibility limit, a zero-scale transition, a cached descriptor edit or a geometry diagnostic. |
| Traversal limits | Scoped refresh disabled, an incomplete baseline, a depth or visit limit, insufficient remaining snapshot visits or an oversized mesh. |

The C ABI regression in `adapters/c_api/tests/c_api_inline_batch_test.cpp`
compares retained deltas with independent full snapshots over 70 ticks.

Switch/LOD selection on its own uses `DirtyActiveChild` and the retained-path
walk under [View-dependent placements](#view-dependent-placements). Design:
[ADR-0115](../../explanation/decisions/0115-session-load.md#scoped-structural-deltas).

### Replacement deltas

- `removed` contains every previously live ID and `added` contains the
  complete current snapshot.
- Apply removals before additions; dense IDs can occur in both.
- Release their live content-cache entries before accepting new records;
  actual GPU destruction remains fence-controlled by the consumer.
- IDs and borrowed references must not be treated as persistent across this
  boundary.
- The snapshot resets caches and moves every geometry to a new content version
  (see [Geometry content identity](#geometry-content-identity)).
- `cameraChanged`, `fogChanged`, `backgroundChanged` and `lightsChanged` compare
  against the previous delta, as on an incremental tick.
- The full walk uses the existing traversal budget and may report a partial
  view through `budgetExceeded()` and `RenderDelta::truncated`.
- It costs O(visited scene paths) plus mesh/material extraction, including
  unchanged placements.
- Scalar geometry/material/TRS ticks retain the incremental and shared-mesh
  paths except for humanoid configuration and the descriptor dependencies
  described below.
- This avoids stale dependencies after geometry replacement, forgotten
  reattachment of a removed path, last-writer-only USE-group placement
  rebuilding, and walking raw path pointers after a removed subtree has
  already been destroyed.

#### Replacement reasons

`RenderDelta::replacement` holds the `ReplacementReason` of a replacement delta
and is empty otherwise, including for the first delta. C hosts read
`x3d_render_changes.replacement`. `x3d_cave_bench` counts the
[reasons](../benchmarks.md#x3d_cave_bench) over a run.

| Reason | Cause |
|---|---|
| `ViewChange` | `delta()` was asked for another view than the last one. |
| `MissedTick` | A tick that changed the scene was cleared before any delta read it. |
| `NodeEdit` | A non-reporting SFNode or MFNode write outside a scoped child edit, a `visible` change, a `LayerSet.order` edit, or edits of several child lists in one tick. |
| `StructureEdit` | An Inline edit, child edit or other topology change that fails a [scoped check](#scoped-structural-deltas). |
| `DescriptorSource` | A source of a clip plane, LocalFog, shadow flag or humanoid configuration changed. |
| `ZeroScale` | A Transform's scale became zero or stopped being zero. |
| `SelectionWithEdit` | A Switch or LOD choice changed in the same tick as a structural edit. |
| `ViewScopedFrame` | A clip plane or LocalFog below a Billboard or a layout node moved with the viewer. |
| `LayoutClip` | A `LayoutLayer`'s rectangle changed. |
| `VisibilityHint` | A placement's `visibilityLimit` hint changed. |

`fullSnapshot()` called directly is also authoritative replacement, but returns
only `added`. The caller clears its previous state. For repeated pulls within a tick, see
[delta timing](extract.md#one-delta-per-tick-contract). The extractor keeps no history of missed ticks: when a tick
that changed the scene was cleared before any `delta()` or `fullSnapshot()`
read it (`X3DExecutionContext::droppedDirtyGeneration()`), the next `delta()`
is a replacement delta, so the host and the extractor's own records (`item()`,
`sceneWorldBounds()`) are current again. Skipped ticks that changed nothing
keep deltas incremental.

## Placement identity

With the same scene, view, input sequence and extraction calls, separate
processes assign the same dense `RenderItemId` values. A fresh snapshot
allocates slots in traversal order. Incremental walks process changed
selectors by depth and break ties by discovery order. When several empty
geometries first produce content together, the extractor processes groups
in reverse order of their first pending path to preserve legacy feed order.
Placements within each group follow traversal order. A structural edit
reuses newly freed slots in ascending order.

The pointer hash of a `PathKey` only selects candidates in the local index.
The extractor compares every node in the full path for equality, so two
different paths in the same hash bucket keep separate IDs. Neither the hash
nor the bucket order determines a slot. IDs remain local to the baseline.
Apply removals before additions and discard old slots on a fresh snapshot.
A different edit or selection history can allocate different slots.

IDs follow the traversal only until a delta adds a placement: a Switch that
shows its child late gives it the next free slot. `placementOrder()` returns the
live IDs in the order a fresh snapshot would list them, after every
`fullSnapshot()` and `delta()`. A renderer that draws in this order gets the
picture of a fresh load, because drawing order decides which of two coplanar
surfaces shows and how blended surfaces at one distance stack. The extractor
sorts only the added placements and merges them, and a delta that adds and
removes nothing does no work.

The `x3d_placement_ids` CTest compares the ID lists and their placements
across two processes, including a simultaneous LOD change and return.

- A placement is one distinct PathKey. A node listed twice under the same
  parent (DEF and USE siblings, or a repeated root node) has one path, so it
  is one placement: `added` and `removed` name each ID at most once.
- The geometry, light and LocalFog walks enter such a repeated child once, so
  nested repeats do not multiply the walk.
- Repeats under different parents, or under distinct wrapper nodes, are
  distinct paths and distinct placements (ADR-0015).
- Regression: `runtime/extract/tests/scene_extractor_delta_contract_test.cpp`.

## Scoped render-state replacement contract

`Shape.castShadow`, `RenderItem.clip` (a `LayoutLayer`'s rectangle), `ClipPlane` fields and `LocalFog` fields do not have a dedicated per-item update bucket in `RenderDelta`. Changes to their cached dependencies (including `Layout` field edits or surface resizes that move a `LayoutLayer`'s `PIXEL` rectangle) take the same remove-all-before-add-all replacement path. `visible` is active
traversal state and is classified as `DirtyChildren`, including an initially hidden
branch that has no emitted item or reverse item dependency yet.

- The dependency sets include Shape records (also recognized-empty geometry),
  every encountered ClipPlane and LocalFog before testing `enabled`, and all
  static Transform ancestors of each scoped descriptor placement.
- Ancestor TRS changes therefore refresh world-space planes and world-scaled
  fog ranges, including every USE placement.
- Dependencies are rebuilt on each replacement.
- They are collected by the existing clip/fog walks, not by an additional
  per-tick scene traversal.
- For ClipPlanes and enabled LocalFogs below a Billboard or a layout node, the extractor also
  retains the per-placement scope frame (including disabled planes and scopes
  without items).
- Each tick compares only those stored paths against the eye and up vector of
  the viewer that draws their layer; a changed frame replaces the baseline.
- Billboard scalar edits participate in the scoped node dependencies too.
- This adds O(recorded view-dependent clip-scope paths × path depth) checking;
  stable views and scenes without those scopes do not gain replacement walks.
- Unrelated transforms, including a Shape's frame below an already established
  clip/fog scope, remain incremental and retain their mesh allocations.
- Dirty tracking is node-granular: any `DirtyField` on an indexed Shape or
  scoped source/frame conservatively replaces the snapshot.
- A scoped frame's local/world transform dirtiness does too, even for disabled
  descriptors or empty scopes.
- This deliberately costs a bounded full walk and re-extraction of unchanged
  content on those ticks; it is a correctness fallback, not an
  O(changed-items) claim.
- Replacement refreshes `snapshotLocalFogs()` and item indices together and
  sets `fogChanged` when that list (or the bound Fog) changed.
- Consumers must not interpret a plain `updatedTransform` or `updatedMaterial`
  as permission to refresh unrelated clip or shadow descriptors.
- `scene_extractor_state_delta_test.cpp` exercises posted events through
  `tick()` and compares a channel-respecting consumer mirror against a
  separate fresh extractor: visibility, shadow flags, clip edits and frame
  changes, local fog color/type/range/enabled and scale, disabled/empty/hidden
  scopes, shared placements, unrelated TRS, coalesced edits, and
  camera-only/shared-empty Billboard clip scopes with independent expected
  world-plane values.
- `field_edit_feed_test.cpp` writes random fields of random scenes, applies each
  delta through its documented channels, and compares every record, light, fog,
  camera, background and visibility mask with a fresh extractor.
- Shared enclosing LocalFog groups also have explicit expected per-placement
  ranges before and after ancestor scale changes.
- This establishes delta/snapshot consistency and those snapshot semantics.
- The OpenGL example clips with these planes (`clip_plane_gl_test.py`) and
  fogs each item with its tagged LocalFog (`local_fog_gl_test.py`).

## Optional visibility-limit hints

- `RenderItem::beyondVisibilityLimit` is an origin-distance hint, for both AoS
  and packed placements: distance from the placement’s world-space origin to the selected
  eye is strictly greater than positive `Viewpoint.farDistance`, or, if that
  is not positive, positive `NavigationInfo.visibilityLimit`.
- A head-motion delta retests only the placements the eye has travelled far
  enough to carry across the limit (each is queued by its distance from it),
  plus moved ones and those under a Billboard or Layout frame. A changed limit or placement set retests
  all of them.
- Nonpositive effective limits leave the hint false; equality is false.
- This is neither a bounds test nor a frustum/occlusion guarantee.
- Geometry is still emitted and hosts may ignore it.
- The hint has no narrow `RenderDelta` channel.
- Before consuming a tick, the extractor compares relevant live hints with
  their current values.
- An actual boolean change uses the existing bounded remove-all-before-add-all
  replacement.
- A host must apply removals before additions and read the complete newly
  added records; plain transform/material/camera notifications do not grant
  unrelated descriptor updates.
- This catches far/fallback changes (including binding switches and
  finite-to-unlimited clearing), eye motion and ancestor TRS.
- Added/revived geometry gets its current hint even when the inputs changed
  while that placement was empty.
- Packed emission follows the same rule.
- Unlimited-to-unlimited ticks do no per-item hint checking.
- With a finite limit, changed eye/up/limit inputs require O(live items)
  distance comparisons; static placements reuse their stored world origins.
- Dirty-frame and Billboard placements instead recompose current paths,
  sharing a local-matrix cache (O(affected path lengths)).
- Stable inputs inspect only dirty-frame dependencies; Billboard scalar edits
  also check the recorded Billboard placements.
- No hint change means no extra replacement or mesh allocation, including
  ordinary tracking ticks.
- A crossing does cost a bounded full scene walk and re-extraction of
  unchanged meshes, just like other unsupported per-item descriptor updates;
  this is an explicit correctness fallback, not a fine-grained state channel
  or a replacement on every head update.

`scene_extractor_visibility_delta_test.cpp` checks explicit expected hint values
and a channel-respecting mirror against independent snapshots, including shared
placements, disabled/fallback limits, view motion, bindings, TRS, empty activation
and packed geometry. Billboard transform/LOD refresh remains the separate
view-dependent extraction contract; hint checks use current Billboard frames.

## Incremental geometry ownership and liveness

- A Coordinate, Normal, Color or other direct content child can feed several
  geometry owners.
- Each dirty source resolves to all of those owners, and multiple dirty
  sources coalesce into one cache invalidation and content-version advance per
  owner per tick.
- Each owner's placements rebuild from that owner's primitive type; placements
  with identical geometry and bake parameters continue to share immutable mesh
  storage.
- Unrelated meshes are retained.
- Scoped HAnimSegment displacers still affect only placements within their
  Segment, even when the geometry owner is shared.
- Recognized-empty AoS geometry keeps its source dependencies and placement
  paths.
- Becoming nonempty emits `added`; becoming empty emits `removed`, and
  replaces the stored mesh with the empty result rather than retaining stale
  drawable content.
- An already allocated placement reuses its ID when it becomes nonempty again.
- Initially empty placements allocate no ID until their first nonempty result.
- Transform/material edits while dormant are reflected when a placement
  returns. The extractor retries pending textures before publishing the
  returning placement in `added`. Update buckets never target removed or
  newly added placements.
- This path visits only affected geometry owners/placements, not the entire
  scene.
- `itemCount()` counts allocated dense slots, which may include dormant
  removed items; consumers maintain the live set from `added` and `removed`.
- Empty/nonempty transitions are content changes, so they do not reset the
  baseline.
- The [structural delta rules](#structural-deltas) still apply when
  node-valued fields change.
- These statements concern native AoS geometry; packed resolver retry/liveness
  is a separate seam.

## Related

- [Extraction pipeline](extract.md)
- [Native host contract](../native-host-contract.md)
- [ADR-0069: Selection deltas and cheap ticks](../../explanation/decisions/0069-selection-deltas-and-cheap-ticks.md)
