---
title: Scene graph
summary: The document and scene model, DEF/USE sharing, and the systems that walk it for transforms, bounds, binding, picking and cycle safety.
tags: [subsystem, scene-graph, runtime, def-use]
updated: 2026-12-25
related:
  - ../../explanation/architecture.md
  - dirty-bounds-transform.md
  - execution-context.md
  - extract.md
  - system-viewdependent.md
  - system-viewpointbind.md
  - system-pointing.md
---

# Scene graph

## Purpose

The scene graph subsystem owns the parsed world, its structural indices and cycle handling.

## Behavior

1. Document and scene model — `X3DDocument` wraps an entire `<X3D>` element: header metadata, profile/version, the root `Scene`, and per-parse diagnostics (range warnings, proto warnings, inline warnings). `Scene` holds the root-node vector, the DEF symbol table, ROUTEs, PROTO/ExternPROTO declarations, and IMPORT/EXPORT statements. DEF/USE semantics are identity-sharing: a USE resolves to the exact same `std::shared_ptr<X3DNode>` registered by the prior DEF — no cloning, no indirection object.

2. Structural side-systems — a family of stateless-per-node systems (`TransformSystem`, `BoundsSystem`, `BindingSystem`, `PickSystem`, `DirtyTracker`, `CycleBreaker`, `ViewDependentSystem`, `Billboard`) that traverse the graph via its SFNode/MFNode reflection fields without touching node internals. All state lives in side tables keyed by `const X3DNode*`.

3. Cycle safety — the readers drop a USE that names an enclosing node (see [Parse readers](parse-readers.md)), so a parsed document has no containment cycle. A cycle can still be built through the API before the scene is built (a node reachable from its own ancestor); `CycleBreaker` severs such back-edges once in `buildSceneGraph`. After that, the execution context refuses a containment-field write (cascade delivery, `writeField`, retained input) whose nodes reach the written node, so a Script or host cannot close a cycle at run time: `writeField` answers `Filtered`. Walkers retain their own visited sets and traversal budgets.

The subsystem does not own the event cascade, route propagation, or per-tick behavioral semantics — those live in [Execution context](execution-context.md).

StaticGroup freezes its child assignment boundary for direct writes and routed
events, including batches and writes that reach the group through a PROTO
peer.

## Key files

| File / directory | Role |
|---|---|
| `runtime/X3DScene.hpp` | `x3d::runtime::Scene` — root nodes, DEF table (`defs`), routes, proto/extern-proto declarations, unexpanded `ProtoInstance` list, `resolvedProtoRoutes`, `expandedInlines`, `resolvedInlineRoutes`, `protoRedirects`, `expandedSources`, IMPORT/EXPORT, source UNIT declarations, parse-time `authoredScalarFields`, per-field `normalizedUnitFields`, and weak-node-keyed `unitFieldSources` for PROTO and IS provenance. |
| `runtime/X3DScene.cpp` | Scene methods for DEFs (`define`, `resolve`), prototypes (`findProto`, `declareProto`, `declareExternProto`, `instanceAtPlacement`, `canResumeExternProtos`), ROUTEs (`resolveRoutes`) and child field order (`recordChildField`). Also implements `inlineRoots` and `hasChildScope`. |
| `runtime/X3DAuthoredScalarFields.hpp` | Weak node-identity keys retain which scalar fields were explicitly assigned during parsing and which have been normalized, without keeping nodes alive. Authored marks distinguish omission from an explicit value equal to a generated default; normalized marks prevent repeated conversion across context setup and topology refresh. Neither is a log of later runtime writes. |
| `runtime/UnitConversion.hpp` | Explicit node/field dimension map and `normalizeRuntimeUnits(Scene&)`: applies source UNIT factors to authored known dimensional fields at runtime entry, uses per-field source provenance for expanded PROTO/IS targets, and leaves built-in defaults unchanged. |
| `runtime/X3DDocument.hpp` | `x3d::runtime::X3DDocument` — top-level `<X3D>` object: `version`, `profile` (`Profile` enum), `head` (`Head`), `scene` (`Scene`), `rangeWarnings`, `protoWarnings`, `inlineWarnings`. Also defines `Scene::addRootNode()` (needs complete `X3DNode`). |
| `runtime/X3DRuntime.hpp` | Umbrella include: pulls in `X3DDocument`, `X3DHeader`, `X3DImportExport`, `X3DProto`, `X3DRangeValidate`, `X3DRoute`, `X3DScene` in one include. |
| `runtime/scene/DirtyTracker.hpp` | `DirtyTracker` — per-node dirty-category bitset + changed-node list. Categories: `DirtyLocalTransform`, `DirtyWorldTransform`, `DirtyChildren`, `DirtyField`, `DirtyBounds`. Side table; nothing stored on the node. |
| `runtime/scene/TransformSystem.hpp`, `runtime/scene/TransformSystem.cpp` | `buildIndex` uses `isTransform` and `localMatrix` to index transform-bearing nodes, including `Transform`, `HAnimHumanoid`, `HAnimJoint` and `CADPart`. `worldTransform` returns the cached first-path matrix. `worldTransformAny` reads the live path and `worldTransformUnder` resolves one parent edge. `propagate` updates dirty subtrees and reindexes changed children. `revision` provides a monotonic cache key. |
| `runtime/scene/SceneEdge.hpp`, `runtime/scene/SceneEdge.cpp` | `sceneEdge(node, field)` says what a node field does with the nodes it holds. See [Scene edges](#scene-edges). |
| `runtime/scene/PlacementTraversal.hpp`, `runtime/scene/PlacementTraversal.cpp` | `visitPlacementChildren` lists the children a placed node draws: the chosen Switch or LOD child, the layers in order, a humanoid's skeleton and skin, else every placed field. Also `zeroScale` and `displacingCoordOwner`. The extractor and the visible-placement walk share it. |
| `runtime/events/VisiblePlacements.hpp`, `runtime/events/VisiblePlacements.cpp` | `visitVisiblePlacements` walks what the current view shows without extraction. `visibleGeometryBounds` (viewAll) and `visibleSoundInstances` use it. |
| `runtime/scene/BoundsSystem.hpp`, `runtime/scene/BoundsSystem.cpp` | `buildBounds` and `propagate` maintain local AABBs from the leaves up. The bounds and transform indexes both limit descent to `kMaxNestingDepth`. `localBounds` reads the cached box and `worldBounds` applies the world transform. |
| `runtime/geometry/GeometryBounds.hpp`, `runtime/geometry/GeometryBounds.cpp` | `localGeometryBounds` computes a geometry node's local AABB with the scene's projection. The mesh and bounds paths share arc and text layout calculations. |
| `runtime/geometry/GeometryFields.hpp` | `geombounds::readField` and `getField` read reflected fields; a field that holds another type gives the default, since the scene decides which node sits in a slot. `GeometryBounds.cpp` implements the shared node and numeric readers. |
| `runtime/scene/CycleBreaker.hpp` | `breakContainmentCycles(Scene&)` — DFS (iterative, so graph depth does not grow the native stack) severs SFNode/MFNode back-edges; returns the count of severed edges (0 on valid content). Called once in `buildSceneGraph`. |
| `runtime/scene/BindingStack.hpp` | `BindingStack` — one category's bind/unbind stack following ISO/IEC 19775-1 §7.2.2. Methods: `bind`, `unbind`, `pushDefault`, `top`. Decoupled from context via an `Emit` callback. |
| `runtime/scene/BindingSystem.hpp` | `BindingSystem` — enrols bindable nodes from a `Scene`, wires each node's `set_bind` handler to drive its stack, and default-binds the first of each category. Each enrollment pass visits shared nodes once in depth-first order. Uses a `Poster` + `Clock` callback to avoid an include cycle with `X3DExecutionContext`. |
| `runtime/scene/PickSystem.hpp`, `runtime/scene/PickSystem.cpp` | `PickSystem` — on-demand ray pick: broad phase via a `BoxTree` of world AABBs from `BoundsSystem`, narrow phase analytic (Sphere, Cone, Cylinder), the triangles of every other surface (convex IndexedFaceSet triangle lists with Coordinate and implicit UVs can be scanned directly in blocks of 64 triangles, the rest are a `PickMesh`) or GaussianSplats ellipsoids; a Box, a volume and geometry without a mesh are their AABB. Lines and points are hit within a few pixels. Emits `PickResult` with `path` (root→hit chain), world-space `normal`, and surface `texCoord`. |
| `runtime/scene/DrawnRegion.hpp`, `runtime/scene/DrawnRegion.cpp` | `DrawnRegion` and `PointerSight`: which part of the surface shows the content of a path, and the ray through the pointer there. See [Pointing](system-pointing.md#what-a-pick-leaves-out). |
| `runtime/scene/BoxTree.hpp`, `runtime/scene/BoxTree.cpp` | `BoxTree` — a bounding-volume tree over a numbered list of world boxes. `RayQuery` yields the boxes a ray meets by entry distance, then by number. A box that changes is tested on its own until the next build. A query can take a `RayReach`, which grows each box with its distance. |
| `runtime/scene/PrimitiveBoxes.hpp`, `runtime/scene/PrimitiveBoxes.cpp` | `PrimitiveBoxes` — a hierarchy of boxes over the splats, points or segments of one mesh, sorted along a Morton curve. |
| `runtime/scene/PickMesh.hpp`, `runtime/scene/PickMesh.cpp` | `PickMesh` — the triangles, lines, points or splats of one geometry node with a hierarchy of boxes over them. See [Pointing](system-pointing.md#lazy-pick-index). |
| `runtime/scene/FontScopes.hpp`, `runtime/scene/FontScopes.cpp` | `FontScopes`: which file each Text and FontLibrary comes from. See [Font metrics](system-font-metrics.md#fontlibrary-x3d-41). |
| `runtime/scene/CollisionIndex.hpp`, `runtime/scene/CollisionIndex.cpp` | `CollisionIndex` — the placements an avatar could collide with, in a `BoxTree`. See [Navigation](system-navigation.md). |
| `runtime/scene/Billboard.hpp` | `billboardLocalMatrix()` — pure math helper for §23.4.1 view-facing rotation; standalone to avoid include cycles between `ViewDependentSystem` and `PickSystem`. |
| `runtime/events/ViewDependentSystem.hpp`, `runtime/events/ViewDependentSystem.cpp` | `ViewDependentSystem` — per-tick LOD `level_changed` tracking, `ProximitySensor`/`VisibilitySensor`/`TransformSensor` enter/exit (the latter resolves the target's world frame via `worldTransformAny` so the target reachable through both `targetObject` and a Transform ancestor picks the Transform path). Render-time LOD child selection and Billboard rotation live in the per-path walkers (`SceneExtractor`, `PickSystem`) not here. |
| `runtime/scene/` | Directory for all scene-layer headers; corresponding tests in `runtime/scene/tests/`. |

## Scene edges

`sceneEdge(node, field)` is the one table of what a node field does with the
nodes it holds. Rendering, lights, fog, picking, collision, sensors, bounds and
transforms read it instead of keeping their own field lists.

| Edge | Fields | Followed by |
|---|---|---|
| `Placed` | Every field not listed below | Every walk |
| `Replaced` | `GeoLOD.rootNode` while tiles from `rootUrl` or the child URLs are displayed | No scene walk |
| `Proxy` | `Collision.proxy` | Collision, lights, view and pick sensors |
| `OwnScene` | `RenderedTexture.children` | View sensors; the texture's own render |
| `Named` | A pick sensor's `pickTarget`, `TransformSensor.targetObject`, `LoadSensor.children`, and HAnimHumanoid fields other than `skeleton` and `skin` | The sensor that names it |
| `Reported` | OutputOnly node fields other than `GeoLOD.children` | None |
| `Physics` | `CollisionSensor.collider`, RigidBodyCollection and CollisionCollection fields | Rendering with `emitCollisionProxies` |
| `Region` | `viewport` | None |
| `Metadata` | `metadata`, `MetadataSet.value`, `GeoMetadata.data` | None |

The transform index also gives a frame to nodes that no walk draws: it follows
every edge except `Reported` and a humanoid's `Named` fields, and takes a
sensor's frame for a `Named` node only when nothing places that node.

`runtime/extract/tests/scene_edge_test.cpp` puts the same content behind these
fields and checks where each walk finds it.

## Interfaces and seams

### Exposed interface

The core types are in `namespace x3d::runtime`. The umbrella include is:

```cpp
#include "X3DRuntime.hpp"   // Scene, X3DDocument, Route, PROTO, etc.
```

The document model is a value-semantic aggregate — no virtual dispatch, no hidden state:

```cpp
x3d::runtime::X3DDocument doc;
// After parsing:
x3d::runtime::Scene &sc = doc.scene;
// Resolve a USE to its shared node:
auto node = sc.resolve("MyDEFName");   // nullptr if unknown
// Iterate root nodes:
for (auto &root : sc.rootNodes) { /*... */ }
```

- Parsed prototype instances occupy authored template positions in `rootNodes`
  and ordinary node fields until expansion replaces them in place.
- The structural `protoInstances` records own their pre-expansion source
  values; weak `placementTemplate` links identify their slots.
- Root and child vectors remain the authority for position, including repeated
  USE occurrences and caller reordering/removal.
- An unresolved instance retains an inert template in its position so
  serialization preserves its order.

The structural systems are instantiated as side-tables by the owner (`X3DExecutionContext`) and queried by consumers:

```cpp
x3d::runtime::TransformSystem ts;
ts.buildIndex(scene);
Mat4 world = ts.worldTransform(someNode);

x3d::runtime::BoundsSystem bs;
bs.buildBounds(scene, ts);
Aabb local = bs.localBounds(someNode);
Aabb worldAabb = bs.worldBounds(someNode, ts);

x3d::runtime::PickSystem ps;
ps.build(scene);
auto result = ps.pickClosest(ray, bs, cameraPos, cameraUp);

x3d::runtime::DirtyTracker dt;
dt.markDirty(node, DirtyLocalTransform);
ts.propagate(dt);
bs.propagate(dt, ts);
```

Cycle-breaking runs once after parse:

```cpp
int severed = x3d::runtime::breakContainmentCycles(scene);
```

### Seam points

- DEF/USE identity seam — `Scene::define(name, shared_ptr<X3DNode>)` and `Scene::resolve(name)` are the contract that readers write and the codec writers read. A writer emits `DEF=` on the first encounter and `USE=` on subsequent shared-ptr occurrences; the reader rebuilds the shared identity by calling `resolve()` at USE sites.

- `X3DExecutionContext` owner — the execution context (see [Execution context](execution-context.md)) owns all the side-table systems (`TransformSystem`, `BoundsSystem`, `BindingSystem`, `DirtyTracker`, `PickSystem`) and calls `buildIndex` / `buildBounds` / `enrollScene` after parse and `propagate` after each tick.

- `BindingSystem` Poster + Clock — `BindingSystem::enrollScene(scene, Poster, Clock)` accepts callbacks so the system can post `isBound` / `bindTime` events into the cascade without an include dependency on `X3DExecutionContext`. The execution context supplies `[this](node, field, val){ postEvent(node, field, val); }` as the poster.

- `ViewDependentSystem` consumer — `ViewDependentSystem::update(now, ctx)` is called by the context each tick; it reads `ctx.cameraWorldPosition()`, `ctx.viewMatrix()`, `ctx.worldTransform(node)` and `ctx.boundViewpoint()` — all provided by `X3DExecutionContext`. Hosts can supply [view volumes for VisibilitySensor](system-viewdependent.md#seam-points) through the context.

- `PickSystem` Billboard hook — `PickSystem::pickClosest(ray, bounds, cameraPos, cameraUp)` accepts live camera pose so Billboard nodes orient their geometry during the pick traversal, matching `SceneExtractor`'s per-path walk.

- Reflection traversal — every walker in this layer traverses the graph through `n->fields()` and casts `SFNode` / `MFNode` fields, Generated fields are traversed directly; author fields require explicit store-aware traversal and are not implicitly added to `fields`.

- `buildSceneGraph` calls `breakContainmentCycles` before indexing. `BoundsSystem::buildLocal` also detects back-edges by checking for `kInProgress` in the postorder table.

## Related

- [Architecture](../../explanation/architecture.md)
- [Dirty, Bounds, Transform](dirty-bounds-transform.md)
- [Execution context](execution-context.md)
- [Extract](extract.md)
- [View-dependent behavior](system-viewdependent.md)
- [Viewpoint Binding](system-viewpointbind.md)
- [Pointing-Device Sensors](system-pointing.md)
- [ADR-0016: Cycle Breaker](../../explanation/decisions/0016-cycle-breaker.md)
