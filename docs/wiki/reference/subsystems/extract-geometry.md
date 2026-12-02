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
// If supplied, `recognized` reports whether the builder handles this type,
// including when it emits an empty mesh.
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

`NurbsEval.hpp` evaluates rational curves and surfaces over the active knot
interval `[knot[order−1], knot[dimension]]`. Patch normals follow the cross
product of the two surface derivatives. Positions and normals use
single-precision mesh storage.

| Node | Mesh | Bounds |
|---|---|---|
| `NurbsCurve` | Expanded line pairs with `solid=false`. | Control-point AABB. |
| `NurbsPatchSurface` | Two triangles per grid cell with analytic normals. | AABB covering stored and dehomogenized control points for positive weights. |
| `NurbsTrimmedSurface` | Constrained triangles with analytic normals. Clipped faces with zero area in mesh coordinates are omitted. Without usable contours, uses the patch grid. | Same local AABB as the patch. Extracted scene bounds use the emitted vertices. |
| `NurbsSweptSurface` | Triangles with central-difference normals and unit-square UVs. Carries `crossSectionCurve` perpendicular to the 3D `trajectoryCurve` tangent. | Trajectory control hull expanded by the cross-section radius. |
| `NurbsSwungSurface` | Triangles with central-difference normals and unit-square UVs. Maps the 2D `profileCurve` and `trajectoryCurve` to `(px·tx, px·ty, py)`. | X/Y span the product of profile and trajectory radii, and Z spans the profile height. |

Surface meshes carry `solid`. Patch and trimmed triangles use counterclockwise
winding. `MeshBuildOptions::nurbsWeightMode` defaults to premultiplied control
points. Euclidean mode multiplies each control point by its weight during
evaluation. A `RuntimeSession` uses its selected mode for extraction, picking,
and collisions. When constructing the execution context and extractor
separately, pass the same weight mode to both.

### Patch and trim fields

The patch fields and contour orientation rules are defined in [X3D 4.0 §27.2.5 and §27.4.13](https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/components/nurbs.html#TrimmedNURBS).

| Field | Behaviour |
|---|---|
| `uDimension`, `vDimension`, `uOrder`, `vOrder` | The point count must equal the product of the dimensions. Each order must be at least two and fit its dimension. An unusable patch produces an empty mesh. |
| `uKnot`, `vKnot` | A missing or wrong-length vector uses uniform knots, clamped for open dimensions. An authored vector of the expected length must be finite, nondecreasing, and have a nonempty active interval. Interior knots may repeat up to `order−1` times. The runtime accepts clamped endpoints of multiplicity `order`. |
| `weight` | A missing or wrong-length vector uses unit weights. A complete vector must contain finite positive values. |
| `uClosed`, `vClosed`, `NurbsCurve2D.closed` | Periodic evaluation requires coincident seam controls and compatible weights. Curves require unit weights on the `order−1` controls at each end. An authored clamped knot vector keeps its endpoint interpolation. |
| `uTessellation`, `vTessellation` | A positive value gives that many segments. A negative value multiplies its magnitude by the corresponding control-point count. Zero gives twice the count. The runtime caps each tessellation hint at 1,024 segments after conversion. |
| `trimmingContour` | X3D requires a counterclockwise outer loop. Nested loops alternate winding to cut holes and restore islands. As an extension, a set of clockwise loops alone uses the patch perimeter as its outer loop. |
| `Contour2D.children` | Consecutive segments must join and close in the patch's knot coordinates. Open or zero-area loops are ignored. |
| `ContourPolyline2D.controlPoint` | Supplies the piecewise-linear segment vertices directly. |
| `NurbsCurve2D` | Samples each nonempty knot span. The sampling density uses the largest segment count from the curve's `tessellation` and the patch's `uTessellation` and `vTessellation`. |
| `texCoord` | The default is normalized patch coordinates. Explicit texture points use the patch control net. Each `MultiTextureCoordinate` child supplies a separate UV set in field order. `NurbsTextureCoordinate` evaluates its own rational net at the same normalized fractions. An unusable net uses the default mapping. |
| `addTrimmingContour`, `removeTrimmingContour` | Edit `trimmingContour`. Event delivery publishes the changed list when membership changes. Contour and segment edits refresh extracted geometry and picking. |

`triangulation::triangulate` in `ConstrainedTriangulation.hpp` accepts a closed
polyline boundary, oriented contours, and optional grid dimensions. It returns
indexed counterclockwise triangles with shared vertices along subdivided edges.
A fully clipped patch produces an empty mesh and a ray through it misses.
See [ADR-0084](../../explanation/decisions/0084-nurbs-trim-triangulation.md).

## Related

- [Extraction pipeline](extract.md)
- [Topology classification](extract-topology.md)
- [ADR-0040: NURBS Curve + Patch Tessellation is First-Party, Not a Seam](../../explanation/decisions/0040-nurbs-tessellation-first-party.md)
