---
title: Geometry extraction
summary: buildLocalMesh, the geometry node types MeshBuilder turns into MeshData, and first-party NURBS tessellation.
tags: [subsystem, extract, mesh-builder, nurbs]
updated: 2026-12-02
related:
  - extract.md
  - extract-topology.md
  - ../../explanation/decisions/0040-nurbs-tessellation-first-party.md
  - ../../explanation/decisions/0084-nurbs-trim-triangulation.md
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
                        const geo::GeoProjection &projection,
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
- NURBS curves and patch, trimmed, swept, and swung surfaces (see [NURBS](#nurbs))
- Text: delegated to `buildTextMesh` (see [Text extraction](extract-text.md)); sets `MeshData.isGlyphMesh = true`

## NURBS

`NurbsEval.hpp` is a first-party, node-free math unit (namespace
`x3d::runtime::extract::nurbs`) that evaluates NURBS curves and surfaces over plain
arrays — Cox–de Boor basis, rational (weighted) homogeneous accumulation, periodic
`closed`/`uClosed`/`vClosed` wrap, and analytic surface normals via the quotient rule
(`∂S/∂u = (A_u − w_u·S)/w`, `n = normalize(S_u × S_v)` — no `creaseAngle` post-pass).
Sampling spans the valid domain `[knot[order−1], knot[numCP]]`; authored knot vectors of
the wrong length default to clamped-uniform; weights of the wrong length default to all-1.

| Node | Mesh | Bounds |
|---|---|---|
| `NurbsCurve` | Expanded line pairs with `solid=false`. | Control-point AABB. |
| `NurbsPatchSurface` | Two triangles per grid cell with analytic normals. | Control-point AABB. |
| `NurbsTrimmedSurface` | Constrained triangles with analytic normals. Without usable contours, uses the patch grid. | Conservative AABB of stored and dehomogenized control points for positive weights. Extracted scene bounds use the emitted vertices. |
| `NurbsSweptSurface` | Triangles with central-difference normals and unit-square UVs. Carries `crossSectionCurve` perpendicular to the 3D `trajectoryCurve` tangent. | Trajectory control hull expanded by the cross-section radius. |
| `NurbsSwungSurface` | Triangles with central-difference normals and unit-square UVs. Maps the 2D `profileCurve` and `trajectoryCurve` to `(px·tx, px·ty, py)`. | X/Y span the product of profile and trajectory radii, and Z spans the profile height. |

All five geometry nodes are recognized. The surface meshes carry `solid` and
the applicable winding state. `MeshBuildOptions::nurbsWeightMode` defaults to
premultiplied control points and also accepts Euclidean control points.

### Patch and trim fields

The patch evaluators use the active interval of each knot vector. Trimming
follows [X3D 4.0 §27.2.5 and §27.4.13](https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/components/nurbs.html#TrimmedNURBS).

| Field | Behaviour |
|---|---|
| `uTessellation`, `vTessellation` | A positive value gives that many segments. A negative value multiplies its magnitude by the corresponding control-point count. Zero gives twice the count. |
| `trimmingContour` | Counterclockwise loops retain their interiors. Clockwise loops cut holes. Alternating nested loops cut holes and restore islands. With clockwise loops alone, the patch boundary supplies the outer loop. |
| `Contour2D.children` | Consecutive segments must join and close in the patch's knot coordinates. Open or zero-area loops are ignored. |
| `ContourPolyline2D.controlPoint` | Supplies the piecewise-linear segment vertices directly. |
| `NurbsCurve2D` | Samples each nonempty knot span. The sampling density uses the largest segment count from the curve's `tessellation` and the patch's `uTessellation` and `vTessellation`. |
| `texCoord` | The default is normalized patch coordinates. Explicit texture points are interpolated on the patch control net. `NurbsTextureCoordinate` evaluates its own rational net at the same normalized fractions. An unusable net uses the default mapping. |
| `addTrimmingContour`, `removeTrimmingContour` | Edit `trimmingContour` and publish its changed event. Contour and segment edits refresh extracted geometry and picking. |

`triangulation::triangulate` in `ConstrainedTriangulation.hpp` accepts a closed
polyline boundary, oriented contours, and optional grid dimensions. It returns
indexed counterclockwise triangles with shared vertices along subdivided edges.
Picks test the emitted triangles, including when clipping removes the whole patch.
See [ADR-0084](../../explanation/decisions/0084-nurbs-trim-triangulation.md).

## Related

- [Extraction pipeline](extract.md)
- [Topology classification](extract-topology.md)
- [ADR-0040: NURBS Curve + Patch Tessellation is First-Party, Not a Seam](../../explanation/decisions/0040-nurbs-tessellation-first-party.md)
