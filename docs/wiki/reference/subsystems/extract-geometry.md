---
title: Geometry extraction
summary: Look up built-in mesh extraction, the host external geometry resolver, and checked reads of packed mesh slabs.
tags: [subsystem, extract, mesh-builder, nurbs]
updated: 2026-12-02
related:
  - extract.md
  - extract-topology.md
  - ../../explanation/decisions/0040-nurbs-tessellation-first-party.md
  - ../../explanation/decisions/0085-checked-external-geometry.md
---

# Geometry extraction

`runtime/extract/MeshBuilder.hpp` turns one geometry node into local-frame
`MeshData`. The extractor that calls it is in [Extraction pipeline](extract.md);
topology rules are in [Topology classification](extract-topology.md).

## Entry point

`buildLocalMesh` is the MeshBuilder entry point:

```cpp
// Returns local-frame MeshData; empty mesh = unsupported or legitimately empty.
// `recognized` out-param: false = unknown geometry type (coverage gap), not called
// for legitimately-empty recognized types.
MeshData buildLocalMesh(const X3DNode *geom,
                        const MeshBuildOptions &opt = {},
                        bool *recognized = nullptr);
```

Geometry types handled:

- Composed/indexed sets (T1/T2): `IndexedFaceSet`, `IndexedTriangleSet`, `TriangleSet`, `IndexedTriangleFanSet`, `IndexedTriangleStripSet`, `IndexedQuadSet`, `TriangleFanSet`, `TriangleStripSet`, `QuadSet`
- Height-grid lattice (T2/B5): `ElevationGrid`, `GeoElevationGrid` (geo-projection embedder seam). The shared `emitHeightGrid` honours authored `Color`/`Normal` and `colorPerVertex`/`normalPerVertex` per §13.3.4 (per-vertex → lattice vertex `row*xDim+col`, per-quad → cell `row*(xDim-1)+col`); EXT-001
- Attribute resolution (T3): authored `Normal`/`Color`/`ColorRGBA`/`TextureCoordinate` resolved per corner; flat normals generated when no `Normal` is authored; `creaseAngle` smooth-normal post-pass
- X3D 4.1 `Tangent` on composed geometry: `MeshData::tangents` (xyz plus the bitangent sign in `w`, parallel to `positions`, `hasTangents`). Tangent values take the order and count of `Normal` values (§11.4.13), so they are picked with `normalIndex` and `normalPerVertex`. If any corner has no tangent, the stream is dropped. Tangents are never generated, and they are not changed by `ccw` or `creaseAngle`
- Analytic primitives (T4): `Box`, `Sphere`, `Cone`, `Cylinder` — parametric tessellation driven by `MeshBuildOptions` density knobs
- Extrusion: SCP-frame sweep with `beginCap`/`endCap`, implicit TC3 texcoords. Caps use the IndexedFaceSet ear clipper when `convex=FALSE`. Underdetermined (2-distinct-point / straight) spines use the ADR-0031 local-axis rule (Z = normalize(modelZ − (modelZ·Y)Y), fallback modelX; X = Y×Z) and <2 distinct spine points render nothing (§13.3.5.4.5); EXTRUSION-SCP
- Line/point topology: `IndexedLineSet`, `LineSet`, `PointSet` — `MeshData.topology = Lines/Points`, `solid=false`. Authored `Normal` values follow expanded vertices and enable lighting (§11.2.2.5). Without normals, consumers use `MaterialDesc::unlitGeometryRGBA()` or vertex colors; the fallback uses emissiveColor.
- Fog depths (§24.4.3): a `FogCoordinate` in `fogCoord` (composed, line and point sets, `ElevationGrid`) fills `MeshData::fogDepths`, parallel to `positions`: each corner takes the depth of its Coordinate point (`sourceCoordIndex`) or grid vertex (`latticeIndex`), a short list repeats its last depth, and depths clamp to [0,1]. Both reference renderers blend a fragment by its interpolated depth toward the applicable fog colour instead of the distance-derived interpolant.
- Custom vertex attributes (§31.4.2): `MeshData::vertexAttributes` carries named, fixed-width `FloatVertexAttribute`, `Matrix3VertexAttribute`, and `Matrix4VertexAttribute` streams. Their vertex-major values follow emitted positions through composed-geometry expansion and indexed coordinate lookup.
- Geometry2D (§14): the eight XY-plane primitives — `Arc2D`/`Circle2D`/`Polyline2D` → `Lines`, `Polypoint2D` → `Points` (unlit, `solid=false`), and `ArcClose2D` (PIE/CHORD)/`Disk2D` (fan + annulus; `innerRadius==outerRadius` → a circle line)/`Rectangle2D`/`TriangleSet2D` → `Triangles` with +Z normals and per-node `solid`. Circular primitives use one chord per `2π/64` rad (64 chords per full circle); texture coordinates map the geometry's XY bounding box to `[0,1]²`
- NURBS: `NurbsCurve` → `Topology::Lines`; `NurbsPatchSurface`, `NurbsSweptSurface` and `NurbsSwungSurface` → `Topology::Triangles` with analytic normals + implicit texcoords (see [NURBS](#nurbs))
- Text: delegated to `buildTextMesh` (see [Text extraction](extract-text.md)); sets `MeshData.isGlyphMesh = true`

## External geometry

Set `MeshBuildOptions::externalGeometryResolverWithContext` to a callable of
`ExternalGeometryResult(const ExternalGeometryRequest &)`. `SceneExtractor`
asks it for geometry types outside `buildLocalMesh`'s built-in coverage during
initial extraction and when refreshing geometry.

| Request member | Value |
|---|---|
| `node` | Borrowed pointer to the unrecognized geometry node |
| `baseUrl` | Source document directory from `Scene::nodeBaseUrls`, with the extractor's base as fallback |
| `resourceResolver` | Session byte callback adapted through `resourceResolverFrom`, preferring `SessionOptions::assetResolverWithBase` over `assetResolver` |

Use `resolveCandidates` with the authored URL list and a `ResourceRequest`
whose kind is `AssetKind::ExternalGeometry`. Set its `source`, `baseUrl`, and
`field` from the authoring node and field. The host receives each verbatim,
non-empty candidate in authored order until it answers Ready or Pending. The
host owns resource resolution and decoding, including X3DOM BinaryGeometry.
The extension provides an implementation for `ExternalGeometry`.
[STL resolver](ext-firewall.md#seam-points)

The existing `MeshBuildOptions::externalGeometryResolver` accepts
`ExternalGeometryResult(const X3DNode *, AssetResolver)` and runs when the
contextual callback is absent. Its `AssetResolver` adapts the configured byte
callback to the node's source base. Both forms accept a returned `PackedMesh`
through implicit conversion. An empty mesh converts to Pending,
and the extractor also treats an explicit Ready result with zero vertices as
Pending.

| Result | Extraction behavior |
|---|---|
| Ready | Validate the packed mesh and publish a packed item. Invalid slabs are recorded as Failed with `ResourceDiagnostic::Reason::Malformed`. |
| Pending | Omit the item and retry on an advancing extraction delta. |
| Unsupported | Omit the item, increment `skippedGeometryCounts()`, and retain its diagnostic when the resolver declines the node. |
| Failed | Omit the item, increment `failedGeometryCounts()`, and retain its diagnostic. |

Use `ExternalGeometryResult::unsupported(diagnostic)` and
`ExternalGeometryResult::failed(diagnostic)` to report the reason
(`Unsupported`, `Malformed`, or `Unresolved`), source base, URL, node type,
DEF, and authoring field. The extractor fills missing node and source metadata
and can infer a sole authored candidate from a reflected `url` field. The URL
can be empty for a refusal covering several candidates.
`SceneExtractor::geometryDiagnostics()` retains one entry per
refusing node and replaces or clears it when the node is asked again. Its keys
are borrowed scene node identities. Unsupported and Failed are terminal for
the attempt. A geometry edit or new full extraction can ask again. Full walks
rebuild the diagnostics and counts. Placements sharing a geometry node use
one resolver answer per walk, and each refused placement contributes to the
counts. Unknown geometry without a resolver also counts as skipped.

## Checked packed mesh access

`PackedMesh` owns glTF-style attribute byte slabs, views selected by
`attrib_mask`, and an optional index slab. Construct a
`PackedMeshView` from `runtime/extract/PackedMeshView.hpp` with a mesh that
will stay alive and unmodified for the view's lifetime. Construction checks
the active attribute layouts and any index stream. `valid()` reports success
and `error()` returns the first typed `PackedMeshError` on failure.

| Check | Requirement |
|---|---|
| Attribute layout | A nonempty mesh requires positions. Each view needs an existing buffer, a supported component type, and a count matching `vertex_count`. The offset and stride must align to the component size. `byte_stride == 0` means tightly packed. The final element must fit, with overflow-safe address checks. |
| Attribute components | Position, normal, and color take three or four components. Each UV set takes two. Tangent, joints, and weights take four. Normalization applies to integer components only. |
| Indices | The index slab contains scalar `UShort` or `UnsignedInt` values with no normalization. The count and layout must fit the slab and every decoded index must be less than `vertex_count`. |

`position(i)`, `normal(i)`, `tangent(i)`, `texcoord(set, i)`, `color(i)`,
`joints(i)`, and `weights(i)` read floating-point components from little-endian
slabs. Positions and normals return XYZ, texture coordinates return UV, and
RGB colors read with alpha 1. Optional getters return no value for an absent
attribute, invalid view, or out-of-range access. Normalized integers use glTF
decoding, scaling unsigned values to `[0, 1]` and signed values to `[-1, 1]`.
`index(i)` reads an index or uses the implicit vertex index for a non-indexed
mesh. `triangleCount()` counts complete triangles for triangle topology.
`computeBounds()` scans decoded positions for a local AABB independently of
the resolver-supplied `PackedMesh::bounds`. The host can use these reads to
build an AoS mesh or upload the original slabs directly.

See [ADR-0085](../../explanation/decisions/0085-checked-external-geometry.md).

## NURBS

`NurbsEval.hpp` is a first-party, node-free math unit (namespace
`x3d::runtime::extract::nurbs`) that evaluates NURBS curves and surfaces over plain
arrays — Cox–de Boor basis, rational (weighted) homogeneous accumulation, periodic
`closed`/`uClosed`/`vClosed` wrap, and analytic surface normals via the quotient rule
(`∂S/∂u = (A_u − w_u·S)/w`, `n = normalize(S_u × S_v)` — no `creaseAngle` post-pass).
Sampling spans the valid domain `[knot[order−1], knot[numCP]]`; authored knot vectors of
the wrong length default to clamped-uniform; weights of the wrong length default to all-1.
Two thin `MeshBuilder` arms read the X3D fields and call it:

- `NurbsCurve` → resolves the `controlPoint` child, reads `knot`/`weight`/`order`/
  `tessellation`/`closed`, calls `tessellateCurve`, and emits expanded line-pair
  positions as `Topology::Lines` (`solid=false`, unlit — the B4 convention).
- `NurbsPatchSurface` → resolves the control net + `u*/v*` fields, calls
  `tessellateSurface`, and emits two triangles per grid cell as `Topology::Triangles`
  with populated analytic normals and implicit normalized `(u,v)` texcoords.
- `NurbsSweptSurface` / `NurbsSwungSurface`  → read a 2D control curve (`crossSectionCurve`/`profileCurve` and the swung `trajectoryCurve`) via `tessellateCurve2D` — the shared evaluator lifted to z=0, with `ContourPolyline2D` forced to its piecewise-linear order 2 — plus a 3D `trajectoryCurve` for the swept case.
    - `sweptSurfaceGrid` carries the cross-section in the frame perpendicular to the trajectory tangent (a circle swept along a straight line is a cylinder); `swungSurfaceGrid` builds the classic swung surface `S(u,v) = (px·tx, px·ty, py)` (a line profile swung around a circle is a surface of revolution).
    - Both emit the same `Topology::Triangles` form as the patch surface (central-difference per-vertex normals, unit-square texcoords) and honor `solid`/`ccw`/`tessellation`.

- All five flip to `true` in `recognizedGeometryType()` (kept in lockstep with
  the dispatch).
- `GeometryBounds.hpp` gives them conservative AABB bounds (control-point
  convex hull for curve/patch; for swept the trajectory hull ⊕ the
  cross-section radius; for swung `|px|·|t|` in x/y with the profile height as
  z).
- `NurbsTrimmedSurface` remains unrecognized — it needs 2D contour-loop
  point-in-region clipping plus polygon triangulation in the `(u,v)` domain,
  and no such helper exists — and continues to route through the
  [external geometry fallback](#external-geometry).
- The "first-party, not a seam" rationale is in
  [ADR-0040](../../explanation/decisions/0040-nurbs-tessellation-first-party.md).

## Related

- [Extraction pipeline](extract.md)
- [Topology classification](extract-topology.md)
- [ADR-0040: NURBS Curve + Patch Tessellation is First-Party, Not a Seam](../../explanation/decisions/0040-nurbs-tessellation-first-party.md)
