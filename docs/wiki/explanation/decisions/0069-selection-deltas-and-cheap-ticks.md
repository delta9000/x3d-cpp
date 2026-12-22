---
title: "ADR-0069: Selection deltas and cheap ticks"
summary: Retain placement identity across LOD/Switch selection, separate local bounds from world motion, and notify actual light changes.
tags: [adr, runtime, extraction, performance]
updated: 2026-12-10
related:
  - ../../reference/native-host-contract.md
  - ../../reference/subsystems/extract.md
  - ../../reference/subsystems/dirty-bounds-transform.md
---

# ADR-0069: Selection deltas and cheap ticks

Accepted; implemented. Keep the existing host loop:

```cpp
session.tick(now);
auto changes = session.delta();
```

Previously, a Switch `whichChoice` change or a per-path LOD level change removed
and added the whole extraction baseline. Publish the active placement difference
instead, retaining IDs and immutable meshes for unaffected paths. A first
`level_changed` announcement with unchanged selection publishes no membership
change. Record empty selections too, so a previously empty branch can activate.

Separate `DirtyActiveChild` from `DirtyChildren`: selection changes preserve
node-reference lifetimes and scene indexes. SFNode/MFNode edits, visibility,
scene topology revisions, and existing descriptor invalidation rules keep the
conservative replacement path. Those edits take precedence within a mixed tick.
Consumers must still apply removals before additions and consume every tick.

Re-walk only the switched placements. Each Switch or LOD path whose choice
changed is walked from its current world frame; a switched path below another
one is covered by the outer walk. Records below it leave the published set and
their transform, geometry and material reverse-index entries are removed by
repeating the index construction for their stored paths. Path IDs and immutable
mesh caches are retained, so nested selections and DEF/USE placements stay
independent. This costs O(switched subtrees) on a selection tick. A scene with
state that crosses subtrees falls back to the bounded active-scene traversal
(O(visited active scene paths)): a LocalFog in a changed choice, any RenderedTexture,
ClipPlane, layout node (ScreenGroup, ScreenFontStyle, Layout, LayoutGroup,
LayoutLayer), H-Anim node or DIS PDU visual in the scene, an exhausted walk
budget, or a geometry dropped for size. `MeshBuildOptions::scopedSelectionRefresh
= false` forces that traversal; `scene_extractor_scoped_selection_test.cpp`
checks both against fresh full snapshots on random viewer walks with transform,
shared-material, shared-coordinate and Switch edits. The full traversal's
re-comparison of surviving records (below) applies to it alone. Mesh
caches that lose their active dependencies stay cached as dormant under their own
source index; a field edit on a dormant geometry or its direct source evicts it
and advances its content identity, so inactive edits cannot revive stale bytes
under an old `GeomId`. An unedited level returns with its previous `GeomId` and
mesh, so an LOD boundary crossing does not rebuild meshes. Evicting on every
deselection instead would rebuild and re-version the mesh on each crossing. HAnimSegment-displaced variants are
still evicted on deselection.

The full traversal re-emits each surviving record's material, textures, shader and skin
binding. Compare them with the published values and list changed records in
`updatedMaterial` (`updatedSkinPose` for a skin binding), so a texture that
resolved during a selection tick is not changed silently.

LocalFog indices can shift when branches change. Republish records whose
fog index changes with remove-before-add under their retained ID. Light indices
shift too, but only with the light list, so `lightsChanged` announces them, as it
does for a light's `on` field: re-tag the live records in place. External packed
geometry is re-resolved by this traversal and receives a geometry update even
when its path survives. Direct `fullSnapshot()` retains its authoritative reset
semantics. Snapshot descriptor references remain borrowed until the next full
snapshot or selection refresh.

Compare complete world-resolved `LightDesc` lists for `lightsChanged`. Record
light paths, including disabled lights, to avoid light walks for unrelated
animation. The light collection records them itself (`LightDependencies`), so
they match the graph it reads: subtrees the geometry walk skips (`visible=FALSE`,
`Collision.proxy`, a GeoLOD `rootNode`) are covered, as is each LOD choice there
that follows the viewer. Initial full snapshots set the bit; replacement deltas compare against
the last published values. Camera/background/fog bits remain conservative. Scalar
light edits retain the existing snapshot-index contract.

The CAVEOS probe measured about 32 ms per runtime tick on `bound_500.x3d`, with
8032 descendant Transform dirty entries and only 20 extracted placements. Source
inspection finds that ancestor motion recomposed every descendant's unchanged
local TRS, then bounds propagation treated world-only dirtiness as local-bound
invalidation and scanned child fields. Cache local transform matrices in the
index; recompute them on authored local writes. Invalidate only parent unions
for local TRS motion and ignore world-only bounds seeds. Keep world propagation
through inactive levels, preserving runtime queries. Skip environmental-sensor
reachability work when no such sensors are attached.

The scene routes TimeSensors through `temple-position` into
`lod-position.translation`; its text animations change material colors. LOD
range checks and routed event ordering remain intact. `x3d_runtime_tick_profile FILE N_TICKS` separates
systems/cascade, post-cascade hooks, transforms, bounds, and extraction at 30 Hz
from zero, with a fixed viewer. Optional
`X3DExecutionContext::tick(now, TickTimings*)` enables clock reads only for
profiling; existing one-argument calls keep their form.

Regression cases in `scene_extractor_selection_delta_test.cpp`, registered in
`x3d_extract_tests`, cover stable unrelated IDs, shared LOD paths, empty Switch
selection/reactivation, inactive geometry edits, light notifications, and local
matrix/bounds work. A host that compared light values itself to skip unchanged
lights can drop that comparison; it still needs its structural-rebaseline
lifetime handling.

## Related

- [Native host contract](../../reference/native-host-contract.md)
- [Extraction Pipeline](../../reference/subsystems/extract.md)
- [Dirty Tracking, Transforms, and Bounds](../../reference/subsystems/dirty-bounds-transform.md)
