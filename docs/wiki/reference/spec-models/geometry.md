---
title: Geometry models
summary: What the geometry spec models compare in the meshes a host receives, how they cover curves and curved surfaces, and the inputs they leave open.
tags: [reference, testing, conformance, spec-models, geometry]
updated: 2026-12-25
related:
  - index.md
  - rules.md
  - ../scene-suite.md
  - ../subsystems/extract-geometry.md
---

# Geometry models

A geometry model predicts the mesh a host receives for one geometry node
instead of events. A seed's scene holds `--batch` Shapes, each with a
Material and an ImageTexture, so texture coordinates matter. The scenario is
one tick with `at 0 mesh`, and the runner dumps every item's streams
([runner output](../scene-suite.md#runner-output)). The harness, commands and
report format are on [Spec models](index.md); each model's rules are on
[Spec model rules](rules.md#geometry-models).

## Comparison

| Compared | How |
|---|---|
| Triangles | Matched by their sorted corner positions and their facing: the parity of the corner order, flipped when the mesh reports `ccw` FALSE. Triangle order and vertex sharing are the host interface's choice, so neither is compared |
| A missing or extra triangle | A difference under the node's `triangles` rule. A triangle with coincident or collinear corners is a `may`: it can be dropped |
| Polygons | The observed triangles whose corners are all corners of one predicted polygon must face its front, and their directed edges, after interior edges cancel in pairs, must be the polygon's boundary once each: then every point of the polygon is covered once, whatever triangulation the runtime chose. A sliver on collinear corners covers nothing and its values are not compared |
| Computed positions | A model whose vertices the runtime computes (Extrusion) sets `position_tol`: an observed position within it of a predicted one is taken as that one. Predicted vertices closer than 0.01 apart leave the case open |
| Surfaces | For curved primitives and parametric surfaces whose tessellation the clause leaves to the browser, the model names the parts of the surface instead of triangles. Every observed triangle must have its corners on one part and face its outside; each part's triangles must cover it once, so their edges pair up in opposite directions except along the part's rim; a part that exists must be drawn. Each corner's values are predicted from its position |
| Curves | For Arc2D, Circle2D, NurbsCurve and a Disk2D drawn as a circle, the model names the curve instead of segments. Every observed segment must join two points of it, none twice; ordered by their place along the curve, the vertices must be joined each to the next (and round, for a closed curve), and an open curve's vertices must include both ends |
| Per-corner values | Normal, colour, texture coordinate, tangent, fog depth and custom vertex attributes at each corner of a matched triangle, under the rule that decided each |
| Mesh values | `solid`, and the absence of a colour stream when the node has no color node |

Each matched triangle counts once, and each compared corner value once. A
geometry difference is reported with the one-Shape scene of its case
(`--repro`); the configuration is not shrunk.

## Property nodes and events

| Models | Configurations | Predict |
|---|---|---|
| `<Node>Streams` | Those of the node's first model, with `fogCoord`, `attrib` and, on the triangle and quad sets and IndexedFaceSet, `tangent` nodes added; some use CoordinateDouble | The added values at every corner, beside all the first model predicts |
| `<Node>Edits` | Those of `<Node>Streams`, Extrusion, Polypoint2D and TriangleSet2D, authored with other lists or other property nodes and brought to the drawn values by events | The mesh of the drawn values, whatever the node held before |

An edit replaces a list of the geometry node (`set_coordIndex`, `fanCount`), a
list of a property node (`Coordinate.point`), or a property node itself, which
can also be added or removed with NULL. The events fall on ticks 1 to 3 and the
mesh is read on tick 4. The state between two events can be one the clause
leaves undefined, such as an index past the end of a shortened list.

## NURBS curves and surfaces

`NurbsCurve` and `NurbsPatchSurface` compare rational splines with authored
knots and premultiplied weights (the `NRB-4` reading). They choose control
points so that the X coordinate recovers the normalized curve parameter. Patches also recover
the V parameter from Y, which lets the model compare generated positions,
normals and UVs at whatever parameters the tessellator chose. The cases
vary the signs of the tessellation hints and check coverage of the curve or
surface domain.

`NurbsClosedCurve` and `NurbsClosedSurface` draw rings, tubes and collars whose
closed flags, end points, weights and knots decide whether the spline meets
itself, and check the smoothness at the seam.

`NurbsTrimmedSurface` adds a counterclockwise rectangular boundary and a
nested clockwise hole. It checks that the emitted triangles stay within
the outer boundary and that none cross the hole's interior. It also checks
the untrimmed case with the same rules as a patch. `NurbsTrimmingCurves` draws
the same loops with NurbsCurve2D pieces of order 2, weighted or not, and lets
events add and remove contours and their pieces.

Both patch models also check authored texture coordinates, with a weighted or
unweighted NurbsTextureCoordinate, and that `uClosed`
and `vClosed` leave a patch open whose edges do not meet.

`NurbsSweptSurface` traces a linear section along a straight trajectory.
The clause calls the node the NURBS equivalent of Extrusion, so the model
places the section in the Extrusion SCP: along a +X trajectory the section's
x runs along -Y and its y along +Z. `NurbsSwungSurface` scales an XZ
trajectory by the profile's radius at each Y height. The model reads the profile components as radius
and height. Both models predict front-facing normals and check `solid`.
The clauses and findings record the readings for normals and local frames.

`NurbsSetTessellation` counts the triangle corners of patches while events put
them into a NurbsSet, take them out and change its `tessellationScale` (§27.4.8).

## Values beside the mesh

These models compare what the feed reports with an item in place of its
triangles.

| Model | Checks |
|---|---|
| `Appearance`, `TwoSidedMaterial` | Material values, texture slots, alpha mode and the back faces' material |
| `LineProperties`, `PointProperties`, `FillProperties`, `AcousticProperties` | Each field and its default |
| `TextureProperties` | Each sampler field and its default on seven texture nodes, and the repeat flags without it |
| `MovieTexture`, `MultiTextureCoordinate` | The texture source, and the coordinate set of each channel |
| `AppearanceEdits` | The property nodes and shaders of an Appearance put in, changed and taken away by event |
| `ComposedShader` | The part chosen, its source, and the uniform each author field becomes |
| `GeoLocationPlacement`, `GeoTransformPlacement` | Where the placement's matrix puts points of the content |
| `CADProductStructure` | Where nested CADPart transformations put a CADFace's shape, and that hidden nodes draw nothing |
| `BoundingBoxDisplay` | The box shown under `bboxDisplay`, authored or computed, with nested and hidden children |

## Not modelled

| Model | Left open |
|---|---|
| IndexedFaceSet | Faces with fewer than three distinct vertices, indices out of range, concave faces under `convex` TRUE, faces sharing three vertices; index lists without the -1 markers of `coordIndex` and short attribute lists; authored normals facing against the face; a vertex whose faces `creaseAngle` does not split into groups within it of each other and beyond it of the rest, or where two faces meet within 0.001 rad of it; non-planar and self-intersecting faces (never generated) |
| ElevationGrid | Fewer heights than the grid needs, short colour, normal or texture coordinate lists, authored normals facing against ccw, vertices where `creaseAngle` does not split the faces cleanly in both readings; spacings of zero or less |
| GeoElevationGrid | As ElevationGrid; a GC `geoSystem`; `rotateYUp`; geoid heights |
| GeoCoordinate, GeoLocation, GeoTransform | `rotateYUp`; geoid heights; points more than 2.5 degrees from the zone's meridian; a GeoLocation or GeoTransform without a GeoOrigin; scales of zero or less |
| CADProductStructure | Scales of zero or less; changes at run time; an LOD with more than one level; bounding boxes |
| Box, Cone, Cylinder, Sphere | Sizes of zero or less; how finely curved parts are tessellated; normals and S at a cone's apex and a sphere's poles |
| Extrusion | Between one and n scale or orientation values; spines whose SCP the clause leaves unsettled (a spine doubling back, a Z axis perpendicular to the previous one, a closed spine whose ends disagree or whose closing point is collinear); self-intersecting, concave under `convex` TRUE, or overlapping faces; normals of non-planar quads and of vertices on a straight edge of a face |
| Geometry2D | Radii and sizes of zero or less, innerRadius above outerRadius; how finely arcs and discs are tessellated; LineProperties, FillProperties and point size |
| QuadSet, IndexedQuadSet | Non-planar and self-intersecting quads; indices out of range; short colour, normal or texture coordinate lists; attributes of a quad drawn twice or with a collapsed corner, and of a quad holding a collapsed quad's corners |
| Line and point sets | Indices out of range, counts below two or past the coordinates, a polyline of one vertex where colours go per polyline, index lists without the -1 markers, short colour or normal lists; zero-length segments and the values of a segment drawn twice; texture coordinates, which these nodes have no field for; LineProperties and point size |
| Property nodes | An `attrib` list whose length does not match the vertices (implementation specific, 31.2.2.4), an empty `depth` list, short tangent lists, tangents a browser generates |
| Closed NURBS curves and surfaces | Texture coordinates; weights of a closed surface; normals where edges touch without a smooth closing (open) |
| NurbsTrimmingCurves | Curves of a higher order; loops that do not close, cross or share an edge |
| Triangle sets | Counts below 3, more vertices than the coordinates hold, indices out of range; fewer colours, normals or texture coordinates than coordinates; an authored normal facing against the triangle's front side; fewer normals than triangles with `normalPerVertex` FALSE; attributes of a degenerate triangle and generated normals at a vertex one shares; which of two triangles with the same corners carries which attributes |

## Related

- [Spec models](index.md) and [Spec model rules](rules.md)
- [Scene suite runner output](../scene-suite.md#runner-output)
- [Geometry extraction](../subsystems/extract-geometry.md)
