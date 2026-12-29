---
title: Geometry extraction
summary: Look up built-in mesh extraction, the host external geometry resolver, and checked reads of packed mesh slabs.
tags: [subsystem, extract, mesh-builder, nurbs]
updated: 2026-12-29
related:
  - extract.md
  - extract-topology.md
  - ../../explanation/decisions/0040-nurbs-tessellation-first-party.md
  - ../../explanation/decisions/0088-nurbs-trim-triangulation.md
  - ../../explanation/decisions/0085-checked-external-geometry.md
---

# Geometry extraction

`runtime/geometry/MeshBuilder.cpp` turns one geometry node into local-frame
`MeshData`. The extractor that calls it is in [Extraction pipeline](extract.md);
topology rules are in [Topology classification](extract-topology.md).

## Entry point

`buildLocalMesh` is the MeshBuilder entry point:

```cpp
// Returns local-frame MeshData; empty mesh = unsupported or legitimately empty.
// If supplied, `recognized` reports whether the builder handles this type,
// including when it emits an empty mesh.
MeshData buildLocalMesh(const X3DNode *geom,
                        const geo::GeoProjection &projection,
                        const MeshBuildOptions &opt = {},
                        bool *recognized = nullptr);
```

Geometry types handled:

- Composed/indexed sets (T1/T2): `IndexedFaceSet`, `IndexedTriangleSet`, `TriangleSet`, `IndexedTriangleFanSet`, `IndexedTriangleStripSet`, `IndexedQuadSet`, `TriangleFanSet`, `TriangleStripSet`, `QuadSet`
- Height-grid lattice (T2/B5): `ElevationGrid`, `GeoElevationGrid` (geo-projection embedder seam). The shared `emitHeightGrid` honours authored `Color`/`Normal` and `colorPerVertex`/`normalPerVertex` per §13.3.4 (per-vertex → lattice vertex `row*xDim+col`, per-quad → cell `row*(xDim-1)+col`); EXT-001. A dimension left at 0 is inferred from the height count when it divides evenly; a dimension of 1 draws nothing (ELEV-DIMENSION-ONE). Generated normals are smoothed by `creaseAngle` only with `normalPerVertex` TRUE
- Attribute resolution (T3): authored `Normal`/`Color`/`ColorRGBA`/`TextureCoordinate` resolved per corner; flat normals generated when no `Normal` is authored; `creaseAngle` smooth-normal post-pass. IndexedFaceSet smooths only with `normalPerVertex` TRUE (FALSE keeps one normal per face, §11.3.2); at a corner it sums the unit normal of each face sharing the coordinate whose normal lies within `creaseAngle` of the corner's face, each polygon once whatever its triangulation
- Triangle and quad sets (see [Triangle and quad sets](#triangle-and-quad-sets))
- X3D 4.1 `Tangent` on composed geometry: `MeshData::tangents` (xyz plus the bitangent sign in `w`, parallel to `positions`, `hasTangents`). Tangent values take the order and count of `Normal` values (§11.4.13), so they are picked with `normalIndex` and `normalPerVertex`. If any corner has no tangent, the stream is dropped. Tangents are never generated, and they are not changed by `ccw` or `creaseAngle`
- Analytic primitives (T4): `Box`, `Sphere`, `Cone`, `Cylinder` — parametric tessellation driven by `MeshBuildOptions` density knobs. The browser option [`PrimitiveQuality`](../c-api/services.md#the-browser-object) halves those of the round ones at `Low` (to no fewer than 6) and doubles them at `High` (to no more than 4096), and a change rebuilds their meshes. A negative dimension, which the field ranges exclude, reads as its magnitude in the mesh and the bounds, as for `Rectangle2D`
- `Extrusion`: SCP-frame sweep with `beginCap`/`endCap` and implicit TC3 texcoords (see [Extrusion](#extrusion))
- Line/point topology: `IndexedLineSet`, `LineSet`, `PointSet` — `MeshData.topology = Lines/Points`, `solid=false`. Segments of one polyline [share the vertex where they meet](extract-topology.md#lines). Authored `Normal` values follow the emitted vertices and enable lighting (§11.2.2.5). Without normals, consumers use `MaterialDesc::unlitGeometryRGBA()` or vertex colors; the fallback uses emissiveColor.
- Fog depths (§24.4.3): a `FogCoordinate` in `fogCoord` (composed, line and point sets, `ElevationGrid`) fills `MeshData::fogDepths`, parallel to `positions`: each corner takes the depth of its Coordinate point (`sourceCoordIndex`) or grid vertex (`latticeIndex`), a short list repeats its last depth, and depths clamp to [0,1]. Both reference renderers blend a fragment by its interpolated depth toward the applicable fog colour instead of the distance-derived interpolant.
- Custom vertex attributes (§31.2.2.4): `attrib` on composed geometry, line and point sets and `ElevationGrid` fills `MeshData::vertexAttributes` with named, fixed-width `FloatVertexAttribute`, `Matrix3VertexAttribute`, and `Matrix4VertexAttribute` streams. Each emitted position takes the values of the same source vertex as its fog depth, matrix values in authored order. A vertex past the end of the values gets zeros.
- Geometry2D: the eight XY-plane primitives (see [Geometry2D](#geometry2d))
- NURBS curves and patch, trimmed, swept, and swung surfaces (see [NURBS](#nurbs))
- Text: delegated to `buildTextMesh` (see [Text extraction](extract-text.md)); sets `MeshData.isGlyphMesh = true`

## Extrusion

| Part | Rule |
|---|---|
| Spine | Coincident consecutive points share one SCP. A wholly collinear spine takes the rotation of +Y onto its first segment at every point (§13.3.5.4.3, ADR-0031, EXTRUSION-SCP) |
| Tolerance | Points are coincident or collinear when they are so within the rounding of their float coordinates, or when a bend is below 1e-6 rad, so the size of the extrusion does not matter |
| Nothing to draw | An empty or one-point spine or crossSection, or fewer than two distinct spine points (§13.3.5.4.5) |
| Orientation | Rotates the cross-section within its SCP |
| Sides | A quad is split along the diagonal inside it. `creaseAngle` smooths the sides only, across vertices that share a position, so the seam of a closed crossSection is smooth |
| Caps | Use the IndexedFaceSet ear clipper when `convex` is FALSE. Their normals stay along the SCP's Y axis |
| `ccw` FALSE | Keeps the vertex order and reverses the generated normals, as for the other generated geometry. `MeshData::ccw` says which winding is front |

## Geometry2D

| Nodes (§14) | Topology |
|---|---|
| `Arc2D`, `Circle2D`, `Polyline2D` | `Lines` |
| `Polypoint2D` | `Points`, unlit, `solid=false` |
| `ArcClose2D` (PIE or CHORD), `Disk2D` (fan or annulus), `Rectangle2D`, `TriangleSet2D` | `Triangles` with +Z normals and the node's `solid`. A Disk2D with `innerRadius` equal to `outerRadius` is a circle line |

- Circles use one chord per `2π/64` rad, so 64 for a full one. A sweep a whole number of steps long,
  within float noise, takes exactly that many chords.
- An Arc2D or ArcClose2D is a full circle when `startAngle` equals `endAngle`, when the angles are
  2π or more apart (within 1e-5 rad), or when their difference is nonfinite (§14.3.1, §14.3.2).
- A TriangleSet2D triangle listed clockwise is wound counter-clockwise, so every 2D face fronts +Z
  (§14.2.1).
- Texture coordinates map the geometry's XY bounding box to `[0,1]²`, each axis on its own scale.
  ArcClose2D maps the square round its whole circle, so a wedge shows the part of the image that a
  Disk2D of the same radius shows there.

## Triangle and quad sets

| Rule | Detail |
|---|---|
| Colours | Always apply per vertex, whatever `colorPerVertex` says (§11.4.7 to §11.4.15, §32.4.5, §32.4.6) |
| Generated normals | Without a `Normal` and with `normalPerVertex` TRUE, a corner's normal is the normalized sum of the unit face normals of the triangles that use its coordinate |
| Which triangles count | Those within one fan or strip for TriangleFanSet and TriangleStripSet, and across the whole node for the indexed sets. An IndexedQuadSet quad counts once however it was split (CAD-QUAD-NORMALS) |
| Flat normals | TriangleSet uses each coordinate once, and QuadSet keeps its normals per face (§32.4.6) |
| Authored `Normal` with `normalPerVertex` FALSE | A fan or strip takes one normal (EXT-002) |
| Quads | Split along the diagonal inside the quad, so a concave quad is drawn inside its outline (CAD-QUAD-CONCAVE-SPLIT) |

The builder reads stored float coordinates and indices directly. Projection,
conversion from double precision and H-Anim displacement use a private copy
of the points. For triangle and quad sets, the builder reserves space for
the expanded corners when their count is known and fits the vertex budget.
An out-of-range index disables this reservation. The builder still emits
each valid triangle, including a valid half of a partially invalid indexed quad.

Indexed fans and strips use the original index stream. A negative index
starts a new run. A skipped triangle still advances the strip winding.
With `normalPerVertex` FALSE an authored `Normal` or `Tangent` supplies one
vector for each triangle, counted across all fans or strips with the skipped
ones included (REN-FAN-STRIP-FACE-NORMALS). For QuadSet and IndexedQuadSet it
supplies one for each quadrilateral (CAD-QUAD-FACE-NORMALS).

## Concave faces

`earClipPolygon` cuts an IndexedFaceSet face with `convex` FALSE and an
Extrusion cap. It works in double precision relative to the face's first
corner. A corner repeated in succession counts once. A ring may reach a hole
through a bridge, walking the same edge there and back. A ring that crosses
itself has no defined inside and can be covered in part. Past 4,194,304 corner
and containment tests the rest of the ring becomes a fan.

## Crowded vertices and stream limits

Smoothing compares each pair of triangles at a vertex. Above 1,024 triangles at
one vertex it groups their normals by direction, at most 8 degrees across, and
compares the groups, so the crease angle there holds to within a group's width.

A mesh carries at most 32 texture coordinate sets from one
`MultiTextureCoordinate` and 32 custom vertex attributes. The rest are ignored.

## Triangular IndexedFaceSets

For a convex IndexedFaceSet with generated normals, optional colours and
no authored tangents or texture coordinates,
the builder checks for three valid coordinate indices per face. The last
separator is optional. A valid triangle list gives the exact output size
before allocation. Other layouts use the polygon path, including its
handling of out-of-range coordinates and its one contribution per face
during smoothing.

The expanded `sourceCoordIndex` stream also supplies the adjacency keys.
For densely shared coordinates, smoothing groups corners by source index
and accumulates each sum in triangle order. Coincident points with
different source indices remain separate. `buildLocalMesh` returns the
completed mesh. When the [extraction pipeline](extract.md) defers crease
smoothing, it keeps the expanded positions, winding, source indices and
crease angle. It fills `normals`, `texcoords` and `texcoordSets[0]` at the
first item read or texture bake, without reading the scene again.

## External geometry

Set `MeshBuildOptions::externalGeometryResolver` to a callable of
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

The callback may return a `PackedMesh`, which converts implicitly. An empty mesh converts to Pending,
and the extractor also treats an explicit Ready result with zero vertices as
Pending.

| Result | Extraction behavior |
|---|---|
| Ready | Validate the packed mesh and publish a packed item. Invalid slabs are recorded as Failed with `ResourceDiagnostic::Reason::Malformed`. |
| Pending | Omit the item and retry on an advancing extraction delta. |
| Unsupported | Omit the item, increment `skippedGeometryCounts()`, and retain its diagnostic when the resolver declines the node. |
| Failed | Omit the item, increment `failedGeometryCounts()`, and retain its diagnostic. |

`ExternalGeometryResult::unsupported(diagnostic)` and
`ExternalGeometryResult::failed(diagnostic)` report the reason (`Unsupported`,
`Malformed` or `Unresolved`), source base, URL, node type, DEF and authoring
field. The extractor fills in missing node and source metadata, and can infer a
sole authored candidate from a reflected `url` field. The URL can be empty for
a refusal covering several candidates.

`SceneExtractor::geometryDiagnostics()` keeps one entry per refusing node, keyed
by borrowed scene node identity, and replaces or clears it when the node is
asked again.

- Unsupported and Failed are terminal for the attempt. A geometry edit or a new
  full extraction can ask again.
- Full walks rebuild the diagnostics and counts.
- Placements sharing a geometry node use one resolver answer per walk, and each
  refused placement contributes to the counts.
- Unknown geometry without a resolver also counts as skipped.

When a Switch or LOD resolves changed packed geometry at the same URL,
every active USE shares the new payload and a fresh `GeomId`. A scoped
walk reports surviving placements in `updatedGeometry`. If the answer
matches the survivor’s layout, draw state, bounds and bytes, the scoped
walk reuses its upload key without a geometry update. A refusal removes
the surviving placements. When a later walk receives a Ready answer,
`added` includes every selected placement waiting for that geometry,
including USEs outside the switched branch.

## Checked packed mesh access

`PackedMesh` owns glTF-style attribute byte slabs, views selected by
`attrib_mask`, and an optional index slab. Construct a
`PackedMeshView` from `runtime/geometry/PackedMeshView.hpp` with a mesh that
will stay alive and unmodified for the view's lifetime. Construction checks
the active attribute layouts and any index stream. `valid()` reports success
and `error()` returns the first typed `PackedMeshError` on failure.

| Check | Requirement |
|---|---|
| Attribute layout | A nonempty mesh requires positions. Each view needs an existing buffer, a supported component type, and a count matching `vertex_count`. The offset and stride must align to the component size. `byte_stride == 0` means tightly packed. The final element must fit, with overflow-safe address checks. |
| Attribute components | Position, normal, and color take three or four components. Each UV set takes two. Tangent, joints, and weights take four. Normalization applies to integer components only. |
| Indices | The index slab contains scalar `UShort` or `UnsignedInt` values with no normalization. The count and layout must fit the slab and every decoded index must be less than `vertex_count`. |

These calls read floating-point components from little-endian slabs, so the host can build an AoS mesh
or upload the original slabs directly:

| Call | Returns |
|---|---|
| `position(i)`, `normal(i)` | XYZ |
| `texcoord(set, i)` | UV |
| `color(i)` | RGBA. RGB colors read with alpha 1 |
| `tangent(i)`, `joints(i)`, `weights(i)` | Four components |
| `index(i)` | The index, or the implicit vertex index for a non-indexed mesh |
| `triangleCount()` | Complete triangles, for triangle topology |
| `computeBounds()` | A local AABB of the decoded positions, independent of the resolver-supplied `PackedMesh::bounds` |

Optional getters return no value for an absent attribute, invalid view, or out-of-range access.
Normalized integers use glTF decoding: unsigned values scale to `[0, 1]` and signed values to `[-1, 1]`.

`unpackMesh(packed)` (`RenderItem.hpp`) builds that `MeshData`: positions,
normals, tangents, texture coordinate sets, colours and explicit indices.
`texcoordSetCount(packed)` counts TexCoord0, then TexCoord1 only beside it.
A three-component colour view reads with alpha 1 and leaves `colorsHaveAlpha`
false. Joints and weights are not carried, and a layout the view rejects gives
an empty mesh. A packed placement's `RenderItem::mesh` stays the empty
placeholder; the C adapter unpacks on mesh read ([C API](../c-api/render-feed.md#external-geometry)).

See [ADR-0085](../../explanation/decisions/0085-checked-external-geometry.md).

## NURBS

`NurbsEval.cpp` evaluates rational curves and surfaces over the active knot
interval `[knot[order−1], knot[dimension]]`. Patch normals follow the cross
product of the two surface derivatives. Where that vanishes, as at a pole whose
row of control points coincides, a mesh vertex takes the normal the surface has
just beside it, or that of a triangle using the vertex. Positions and normals use
single-precision mesh storage.

`SurfaceSampler` evaluates the samples of a mesh. At a fixed parameter on one
axis it reduces the control net to a curve and keeps that curve for the samples
that follow, so a sample blends `order` points rather than `uOrder × vOrder`. A
patch grid shares rows of constant v, a trimmed mesh its cuts of constant u.

| Node | Mesh | Bounds |
|---|---|---|
| `NurbsCurve` | One polyline with `solid=false`. | AABB covering stored and dehomogenized control points for positive weights. |
| `NurbsPatchSurface` | Two triangles per grid cell with analytic normals. | AABB covering stored and dehomogenized control points for positive weights. |
| `NurbsTrimmedSurface` | Constrained triangles with analytic normals. Clipped faces with zero area in mesh coordinates are omitted. Without usable contours, uses the patch grid. | Same local AABB as the patch. Extracted scene bounds use the emitted vertices. |
| `NurbsSweptSurface` | The tessellated `crossSectionCurve` swept along the tessellated `trajectoryCurve` as an uncapped Extrusion: each section lies in the Extrusion SCP (13.3.5), section x along SCP x and section y along SCP z, smooth normals and Extrusion texture coordinates. | Trajectory control hull expanded by the radius of the cross-section's control hull, weights included as for the curve. |
| `NurbsSwungSurface` | Triangles with normals from the tangents of both curves and unit-square UVs. A corner of either curve, and the seam of a closed one, takes the mean of its two directions. Maps the 2D `profileCurve` and `trajectoryCurve` to `(px·tx, py, px·ty)`. | X/Z span the product of the profile and trajectory control hulls, and Y spans the profile hull's height. |

Surface meshes carry `solid`. Patch and trimmed triangles use counterclockwise
winding. The `ccw` field on swept and swung surfaces selects the front face
and the direction of the emitted normals. `MeshBuildOptions::nurbsWeightMode` defaults to premultiplied control
points. Euclidean mode multiplies each control point by its weight during
evaluation. A `RuntimeSession` uses its selected mode for extraction, picking,
and collisions. When constructing the execution context and extractor
separately, pass the same weight mode to both.

### Patch and trim fields

The patch fields and contour orientation rules are defined in [X3D 4.0 §27.2.5 and §27.4.13](https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/components/nurbs.html#TrimmedNURBS).

| Field | Behaviour |
|---|---|
| `uDimension`, `vDimension`, `uOrder`, `vOrder` | The point count must equal the product of the dimensions. Each order must be at least two, fit its dimension and not exceed 128 (`kMaxOrder`, which holds for curves too). An unusable patch produces an empty mesh. |
| `uKnot`, `vKnot` | A missing or wrong-length vector uses uniform knots, clamped for open dimensions. An authored vector of the expected length must be finite, nondecreasing, and have a nonempty active interval. Interior knots may repeat up to `order−1` times. The runtime accepts clamped endpoints of multiplicity `order`. |
| `weight` | A missing or wrong-length vector uses unit weights. A complete vector must contain finite positive values. |
| `uClosed`, `vClosed`, `NurbsCurve2D.closed` | Periodic evaluation requires coincident seam controls and compatible weights. Curves require unit weights on the `order−1` controls at each end. An authored clamped knot vector keeps its endpoint interpolation. |
| `uTessellation`, `vTessellation` | A positive value gives that many segments. A negative value multiplies its magnitude by the corresponding control-point count. Zero gives twice the count. The runtime caps each tessellation hint at 1,024 segments after conversion, and reduces both counts when the samples times the control points each one blends pass 2^28 (`fitSurfaceWork`). A bicubic patch never reaches that. |
| `trimmingContour` | X3D requires a counterclockwise outer loop. Nested loops alternate winding to cut holes and restore islands. As an extension, a set of clockwise loops alone uses the patch perimeter as its outer loop. |
| `Contour2D.children` | Consecutive segments must join and close in the patch's knot coordinates. Open or zero-area loops are ignored. Points whose u or v differ by at most 1e-12 of the patch's range share that value. |
| `ContourPolyline2D.controlPoint` | Supplies the piecewise-linear segment vertices directly. |
| `NurbsCurve2D` | Samples each nonempty knot span. The sampling density uses the largest segment count from the curve's `tessellation` and the patch's `uTessellation` and `vTessellation`. |
| `texCoord` | The default is normalized patch coordinates. Explicit texture points use the patch control net. Each `MultiTextureCoordinate` child supplies a separate UV set in field order. `NurbsTextureCoordinate` evaluates its own rational net at the same normalized fractions. An unusable net uses the default mapping. |
| `NurbsSet` | §27.4.8: each `NurbsPatchSurface` or `NurbsTrimmedSurface` in a set's `geometry` (the first set in scene order when several hold it) is tessellated with one segment count in both directions: the largest count any member would use on its own, times `tessellationScale` (a nonpositive or nonfinite scale reads as 1), capped at 1,024 (`nurbsSetSegments`). Members sharing a border edge with the same knots therefore get the same border samples. The set itself draws nothing; its members draw through the Shapes that hold them. `addGeometry` and `removeGeometry` edit `geometry` as `addChildren` and `removeChildren` do a child list. A field change on the set rebuilds the snapshot. |
| `addTrimmingContour`, `removeTrimmingContour` | Edit `trimmingContour`. Event delivery publishes the changed list when membership changes. Contour and segment edits refresh extracted geometry and picking. |

`triangulation::triangulate` in `ConstrainedTriangulation.hpp` accepts a closed
polyline boundary, oriented contours, and optional grid dimensions. It returns
indexed counterclockwise triangles with shared vertices along subdivided edges.
A fully clipped patch produces an empty mesh and a ray through it misses.
The sweep is quadratic, so more than `kMaxTriangulationEdges` (8,192) boundary
and contour edges, a grid axis above 1,024, or more than
`kMaxTriangulationCrossings` (65,536) edge crossings returns an empty
triangulation, and the trimmed surface draws nothing.
See [ADR-0088](../../explanation/decisions/0088-nurbs-trim-triangulation.md).

## Related

- [Extraction pipeline](extract.md)
- [Topology classification](extract-topology.md)
- [ADR-0040: NURBS Curve + Patch Tessellation is First-Party, Not a Seam](../../explanation/decisions/0040-nurbs-tessellation-first-party.md)
