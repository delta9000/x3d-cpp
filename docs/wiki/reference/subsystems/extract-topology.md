---
title: Topology classification
summary: How extracted primitives are classified as triangles, lines or points, so that every renderer agrees on the draw mode.
tags: [subsystem, extract, topology, mesh, lines, points]
updated: 2026-12-25
related:
  - ../../explanation/architecture.md
  - extract.md
---

# Topology classification

## Purpose

`Topology` is a three-value scoped enum that labels the draw mode of every mesh the extraction pipeline produces. It answers the question "what primitive does each run of indices describe?" so `MeshBuilder`, `PackedMesh`, `MeshData`, and consumer renderers all share a single vocabulary without encoding the answer as a raw integer or a boolean pair.

## Behavior

`MeshData` in `RenderItemMesh.hpp` and `PackedMesh` in `PackedMesh.hpp` both include `Topology.hpp` and default to `Triangles`. Neither descriptor depends on the other.

## Key files

| File | Role |
|---|---|
| `runtime/geometry/Topology.hpp` | Defines `enum class Topology { Triangles, Lines, Points }` in `x3d::runtime::extract`. The entire subsystem is this one 8-line header. |
| `runtime/geometry/RenderItemMesh.hpp` | `MeshData::topology` carries the classification for AoS geometry. |
| `runtime/geometry/PackedMesh.hpp` | Includes `Topology.hpp`; `PackedMesh::topology` carries the classification for binary-slab geometry. |
| `runtime/geometry/MeshBuilderLinesAndPoints.cpp` | Sets `topology` to `Lines` or `Points` in the B4 line/point branches (`IndexedLineSet`, `LineSet`, `PointSet`). |
| `runtime/geometry/TextExtract.hpp` | Explicitly sets `mesh.topology = Topology::Triangles` to make the glyph-quad path unambiguous. |
| `runtime/extract/tests/mesh_builder_topology_test.cpp` | Primary acceptance suite for the B4 topology extension. |
| `runtime/extract/tests/mesh_builder_default_texcoords_test.cpp` | Confirms lines/points carry no implicit UV and that topology propagates through the texcoord path. |
| `runtime/extract/tests/text_extract_test.cpp` | Asserts `Topology::Triangles` on glyph-quad output. |

## Interfaces and seams

### Exposed interface

```cpp
// runtime/geometry/Topology.hpp
namespace x3d::runtime::extract {
enum class Topology { Triangles, Lines, Points };
} // namespace x3d::runtime::extract
```

That is the complete public surface of this subsystem. There are no functions, no class members, no registration calls.

### Where the value lives on descriptors

`MeshData` in `runtime/geometry/RenderItemMesh.hpp` carries the draw mode for AoS geometry.

```cpp
Topology topology = Topology::Triangles; // B4: Triangles (default) / Lines / Points.
```

`PackedMesh` (the binary-slab geometry descriptor, defined in `runtime/geometry/PackedMesh.hpp`):

```cpp
Topology topology = Topology::Triangles;
```

Both fields default to `Triangles`, so code written before B4 is unaffected.

### Lines

`indices` holds a pair for each segment. A segment whose first index equals the
last index of the segment before it continues the same polyline, and a
`LineProperties.linetype` pattern carries on across the two (§12.4.4). The
segments of IndexedLineSet, LineSet, Polyline2D, Arc2D, Circle2D and NurbsCurve
share the vertex where they meet, so `indices` is not a plain 0, 1, 2 run. Two
polylines never share a vertex, so each one starts its pattern afresh.

### Seam points

- MeshBuilder → MeshData — `mesh_detail::buildMesh()` in `runtime/geometry/MeshBuilder.cpp` builds the AoS mesh. Its line and point builder in `runtime/geometry/MeshBuilderLinesAndPoints.cpp` sets `mesh.topology = Topology::Lines` in the `IndexedLineSet` and `LineSet` branches, and `mesh.topology = Topology::Points` in the `PointSet` branch. All other branches (T1/T2 composed sets, T4 analytic primitives, Text glyph quads) leave the default `Triangles`.
- An embedder supplying a `PackedMesh` fills `PackedMesh::topology`.
  `PackedMeshView::triangleCount()` uses this value, and consumers read it at
  draw time. [External geometry contract](extract-geometry.md#external-geometry)
- Consumer renderer — the renderer reads `MeshData::topology` (or `PackedMesh::topology`) and selects `GL_TRIANGLES`, `GL_LINES`, or `GL_POINTS`. As documented in `RenderItemMesh.hpp`, meshes without normals use unlit shading and omit the normal matrix and light uniforms. Lines and points with authored normals can be lit. Both use `solid = false` to disable face culling.

## Related

- [Extract subsystem](extract.md)
- [Architecture](../../explanation/architecture.md)
