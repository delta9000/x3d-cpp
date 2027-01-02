---
title: Dirty tracking, transforms and bounds
summary: Dirty-flag propagation, world-transform accumulation, and bounding-volume computation across the scene graph.
tags: [subsystem, dirty-tracking, transforms, bounds, cycle-breaker]
updated: 2027-01-02
related:
  - ../../explanation/architecture.md
  - scene-graph.md
  - math.md
  - ../../explanation/decisions/0016-cycle-breaker.md
---

# Dirty tracking, transforms and bounds

## Purpose

This subsystem records which nodes changed during a tick, propagates world-space transforms down the transform hierarchy incrementally, and maintains local-frame axis-aligned bounding boxes (AABBs) for every scene-graph node. It owns the contract that renderers and pick-systems can read the current world matrix or AABB of any node via a side table without touching the node object itself. Malformed scenes containing containment cycles are sanitised once at scene-build time by `CycleBreaker`, converting the graph to a DAG so every downstream recursive walker is safe.

## Key files

| File | Role |
|---|---|
| `runtime/scene/DirtyTracker.hpp` | Per-node dirty-category bit flags + ordered changed-node list; the central tap the event cascade and field-write seam write into each tick |
| `runtime/scene/TransformSystem.hpp`, `runtime/scene/TransformSystem.cpp` | Transform-hierarchy index, world-matrix side table, and incremental `propagate()` pass driven by `DirtyLocalTransform` flags |
| `runtime/scene/BoundsSystem.hpp`, `runtime/scene/BoundsSystem.cpp` | Local-frame AABB side table, post-order build, and incremental bottom-up `propagate()` pass driven by any dirty flag |
| `runtime/geometry/GeometryBounds.hpp`, `runtime/geometry/GeometryBounds.cpp` | Type-dispatched local AABB computation for geometry leaves (Box, Sphere, Cone, Cylinder, IFS-via-coord, ElevationGrid, Extrusion, Text, …) |
| `runtime/scene/NodeListDiff.hpp` | `diffNodeLists`: which nodes left and joined an edited list, at one comparison for each node that keeps its neighbours |
| `runtime/scene/CycleBreaker.hpp` | One-shot DFS that severs containment back-edges so the graph is a DAG before any walker runs |

## Interfaces and seams

### Exposed interface

```cpp
namespace x3d::runtime {

// --- DirtyTracker ---
enum DirtyFlags : unsigned {
  DirtyNone           = 0,
  DirtyLocalTransform = 1u << 0,  // a Transform's TRS field changed
  DirtyWorldTransform = 1u << 1,  // world matrix recomputed this tick
  DirtyChildren       = 1u << 2,  // node-reference or visibility changed
  DirtyField          = 1u << 3,  // any other field changed
  DirtyBounds         = 1u << 4,  // AABB needs recompute
  DirtyActiveChild    = 1u << 5,  // Switch/LOD selection; references stay valid
};

class DirtyTracker {
public:
  void markDirty(const X3DNode *n, unsigned flags);
  unsigned flags(const X3DNode *n) const;
  const std::vector<const X3DNode *> &changedNodes() const;
  void clear();
};

// --- TransformSystem ---
class TransformSystem {
public:
  void buildIndex(const Scene &scene);          // call once at scene load
  Mat4 worldTransform(const X3DNode *n) const;  // first-path world; non-Transform nodes inherit the nearest Transform ancestor on the first path; identity if not indexed
  Mat4 worldTransformAny(const X3DNode *n, const DirtyTracker *dirty = nullptr) const; // any node: Transform = own world; non-Transform = nearest ancestor Transform's world (walked UP via the parent index, computed live each call so mid-tick `setF` on translation is reflected immediately — unlike the cached `worldTransform`, which only refreshes via `propagate()` at tick end). With `dirty`, a non-geo Transform that `dirty` does not mark reuses `cachedLocal` (X3DExecutionContext::worldTransformTracked; ViewDependentSystem's per-tick LOD pass)
  Mat4 worldRotationAny(const X3DNode *n) const; // the rotations alone along that path (§24.2.1 backgrounds); a non-uniform scale above a rotation does not skew it
  Mat4 worldTransformUnder(const X3DNode *parent, const X3DNode *n) const; // Transform n's world through one parent edge (live); a DEF/USE node under two parents has a distinct world per parent
  void propagate(DirtyTracker &dirty);           // per-tick incremental pass (local transforms + DirtyChildren re-index)
  std::uint64_t revision() const;               // monotonic; bumps on any world-matrix or index change (cheap cache key)
  static Mat4 localMatrix(const X3DNode *n, const geo::GeoProjection &projection);
  static Mat4 localRotation(const X3DNode *n, const geo::GeoProjection &projection); // the rotation field, within the node's geographic frame if it has one
  static bool isTransform(const X3DNode *n);    // shared predicate
};

// --- BoundsSystem ---
class BoundsSystem {
public:
  void buildBounds(const Scene &scene, const TransformSystem &ts); // call once at scene load
  const Aabb &localBounds(const X3DNode *n) const;
  Aabb worldBounds(const X3DNode *n, const TransformSystem &ts) const; // lazy: localBounds + worldTransform
  void propagate(DirtyTracker &dirty, const TransformSystem &ts);       // per-tick incremental pass
  void setParticleSource(ParticleSource source);  // §40 live particle extent (installParticleSystems)
};

// --- CycleBreaker ---
// Returns the number of back-edges severed (0 for any well-formed scene).
int breakContainmentCycles(Scene &scene);

} // namespace x3d::runtime
```

Key properties:

- Dirty, transform and bounds state live in side tables keyed by node pointer. `DirtyTracker` stores nodes and flags in first-write order. A matching first write overwrites the previous tick's flags. Repeated writes merge flags only into entries already marked this tick. A pointer index handles changes in order.
- For a tree captured at creation or during an Inline mount, the transform index stores the original parent edges and weak node identities in preorder. The first `DirtyChildren` comparison expands this list into mutable adjacency and lifetime tables. The expansion uses the captured edges even when an edit has already removed a child. Shared graphs build the tables at load time. See [ADR-0115](../../explanation/decisions/0115-session-load.md).
- Each bounds entry holds its parent and child lists. An edge holds the neighbour's entry as well as its node, so propagation climbs a deep hierarchy without a table lookup. Dropping an entry drops the edges to it. Each list stores up to two edges directly and uses the same space for a vector on the third edge. Unloading an Inline releases the vector if at most two children remain. The bounds index pools storage for its entries so a later Inline mount can reuse space released by an unload.
- When scene capture produces a verified forest, `X3DExecutionContext::indexSceneTree` passes the same preorder to the transform and bounds indexes. `BoundsSystem::buildSubtree` visits each placement once. It passes field dependencies down from geometry and geographic frames, then computes each local box in child order and assigns its postorder position. Late Inline mounts sort just before their Inline without renumbering existing entries.
- Incremental propagation — `TransformSystem::propagate` visits two kinds of change.
    - For a `DirtyLocalTransform` it finds the minimal set of subtree roots (dirtied, no dirtied ancestor) and re-accumulates world matrices down from each.
    - For a `DirtyChildren` (a non-reporting `SFNode`/`MFNode` field such as `Shape.geometry`, or `visible` changing active traversal) it re-walks only that node's changed direct children: new children (and their whole subtrees, across every DEF/USE edge) are indexed and their worlds computed, removed children are dropped when no other parent still reaches them, and unchanged children are left untouched — `reindexChildren` (`runtime/scene/TransformSystem.cpp`).
    - The render-item extractor separately takes a scoped walk or one replacement snapshot for structural dirtiness (see [structural deltas](extract-deltas.md#structural-deltas)).
    - Removing an edge to a still-shared subtree triggers one transform-index rebuild from live roots, so non-Transform descendants and flattened Transform edges also get current ancestor frames.
    - Switch/LOD selection changes are marked `DirtyActiveChild`, which leaves the transform and bounds indexes in place.
    - The transform index caches unchanged descendant local matrices, so moving an ancestor recomposes only authored local changes; the cache refreshes on `DirtyLocalTransform` or `DirtyField`, and a GeoLocation/GeoTransform `geoSystem` write is classified `DirtyLocalTransform` so the geo frame is recomposed in the same tick.
    - `BoundsSystem::propagate` ignores world-only dirty nodes.
    - A local TRS edit invalidates parent unions and keeps the edited Transform's own local box; geometry and field edits invalidate their node and all parents before a memoized post-order recomputation.
    - This updates every USE placement and joins diamond-shaped paths only after their children are current.
    - A changed local Transform matrix invalidates parent unions even when that Transform's own local AABB is unchanged.
    - An unchanged computed bound does not bump the bounds revision. Any change does, however small: an ancestor's scale can make it large.
    - A write to a `GeoOrigin` marks each geographic frame that reads it `DirtyLocalTransform`.
- Lifetime. Indexes keep weak node identities, so a field replacement may immediately destroy the old geometry. Transform removal uses cached classification. Bounds checks direct children against the indexed order and verifies lifetimes. On a mismatch it drops the nodes that left and indexes only the subtrees that arrived. A structure it cannot follow that way rebuilds the index.
- Large groups. Both indexes compare the old and new child lists in order, so an edit in a group of thousands looks up only the nodes that came, went or moved. The transform index keeps a list for that from a parent's first edit on.
- Root nodes. `X3DExecutionContext::rootNodesChanged` passes the root nodes that came and went to `editRoots` of both indexes, which walks only those subtrees and rebuilds the index when it cannot follow the change. A host that edits `Scene::rootNodes` itself calls it, or rebuilds the indexes.
- First-path vs per-parent world. `world_`/`worldTransform` keep one first-path matrix for each Transform. `worldTransformUnder(parent, n)` resolves the world through a specific parent edge live (`worldTransform(parent) * localMatrix(n)`). [Extraction](extract.md) and picking resolve shared placements per path. Both read each node field through its [scene edge](scene-graph.md#scene-edges). A node that only a sensor names has the sensor's frame until the scene places it, wherever the sensor stands in the document, and does not enlarge the sensor's bounds.
- Revision counter. `TransformSystem::revision()` is a monotonic `std::uint64_t` bumped by `buildIndex`, by any transform re-accumulation, and by any structural re-walk; a no-op tick leaves it unchanged. It is the intended cache key for consumers that memoize transform-derived state (e.g. a pick index). `structureRevision()` moves only on `buildIndex` and structural re-walks, so caches that hold paths survive transform-only changes. `cachedLocal(n)` returns the local matrix `propagate()` last computed for an indexed transform-bearing node (or `nullptr`), without field reflection.
- Change logs. `TransformSystem::movedNodes()` and `BoundsSystem::changedBounds()` are bounded `ChangeLog`s (`runtime/scene/ChangeLog.hpp`, 8192 entries) of the nodes whose local matrix or local box changed, by revision, so a cache can refresh only what moved. A reader older than the log refreshes everything.
- World bounds are lazy. `BoundsSystem::worldBounds` composes `localBounds` + `TransformSystem::worldTransform` on the fly; no separate world-AABB table is maintained. (A separate `worldTransformAny` walks up the parent index to resolve a target through its nearest ancestor Transform — for callers that need the world frame of a non-Transform node, e.g. `TransformSensor.targetObject`.)
- For shared graphs, `TransformSystem::walk` uses its visited set and `BoundsSystem::index` checks each entry's `indexed` flag. Both record distinct parent edges and descend into each shared subtree once. This preserves per-parent transforms and bounds contributions across USE placements.
- `BoundsSystem::buildLocal` marks the current entry in progress before descending. A back edge to an entry in progress contributes an empty box.

### Seam points

- Field writes — the execution context classifies cascade deliveries and direct `writeField` changes. Structural node references mark child/bounds dirtiness; transform fields mark local transform dirtiness. See `X3DExecutionContext::classifyDirty` for the classification.
- `ExecutionContext` / per-tick driver — After the event cascade settles, the per-tick driver calls `TransformSystem::propagate(dirty)` then `BoundsSystem::propagate(dirty, ts)`. The order is enforced: bounds need the already-updated world transforms. (`DirtyTracker::clear()` is not called here — `X3DExecutionContext::tick` drops the previous tick's changed-set at the *start* of the next tick, before re-evaluating.)
- `TransformSystem::localMatrix(node, projection)` and `isTransform` are shared by bounds, picking, and extraction. Transform-bearing types include Transform, HAnimHumanoid, HAnimJoint, HAnimSite, CADPart, GeoLocation, GeoTransform, and EspduTransform (TRS in the geocentric frame of a non-zero `geoCoords`). Billboard rotation belongs to view-dependent walkers.
- `BoundsSystem::refresh` combines the geometry's own box with its children's boxes in field order. Each child's entry caches its box in the parent's frame until the child's box or local matrix changes; geographic frames are read again each time. A Collision proxy contributes only if it also appears among the children.
- `BoundsSystem::geometryBounds` reads dimensions directly on generated Box, Sphere, Cone and Cylinder instances. Subclasses and other geometry use `localGeometryBounds` in `GeometryBounds.cpp`. Generated types share the field descriptor for `bboxSize` and read its current value on each refresh.
- A geometry node with a Coordinate is bounded by the points it draws: those its complete faces or lines index, or those its counts cover. Points that only other shapes use, or none, do not count. An index list that is empty has an empty box.
- `localGeometryBounds(node, projection, fontMetrics)` shares the `Text` layout engine. See [Text extraction](extract-text.md#seam-points) for the extent and fallback rules.
- Author `bboxSize` / `bboxCenter` override — If a node carries both `bboxSize` fields with all components ≥ 0, `BoundsSystem::authorBounds` uses that box and skips the child union for that node (children still get their own entries computed).
- If initial scene capture fails or encounters a back edge, `X3DExecutionContext::captureSceneNodes` in `runtime/events/X3DExecutionContext.cpp` calls `breakContainmentCycles(scene)` before building the spatial indexes. The cycle breaker needs both `f.get` and `f.set` to remove a back edge. See [ADR-0016](../../explanation/decisions/0016-cycle-breaker.md).

## Related

- [ADR-0016: Containment Cycles Severed Once at Scene Build](../../explanation/decisions/0016-cycle-breaker.md)
- [ADR-0011: ECS-Flavored, Not ECS](../../explanation/decisions/0011-ecs-flavored-not-ecs.md)
- [ADR-0009: sim snapshot-diff](../../explanation/decisions/0009-sim-snapshot-diff.md)
- [Scene graph](scene-graph.md)
- [Math](math.md)
- [Architecture](../../explanation/architecture.md)
