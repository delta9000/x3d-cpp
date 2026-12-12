---
title: Topology classification
summary: Minimal enum that classifies extracted mesh primitives as Triangles, Lines, or Points so the extraction pipeline and renderers agree on draw mode without an ad-hoc integer.
tags: [subsystem, extract, topology, mesh, lines, points]
updated: 2026-12-02
related:
  - ../../explanation/architecture.md
  - extract.md
---

# Topology classification

## Purpose

`Topology` is a three-value scoped enum that labels the draw mode of every mesh the extraction pipeline produces. It answers the question "what primitive does each run of indices describe?" so `MeshBuilder`, `PackedMesh`, `MeshData`, and consumer renderers all share a single vocabulary without encoding the answer as a raw integer or a boolean pair.

## Behavior

The enum was factored into its own header (Phase 1 / B4) so both the AoS path (`MeshData` in `RenderItem.hpp`) and the binary-slab path (`PackedMesh`) can depend on it without either depending on the other. The default value `Triangles` was chosen so every mesh that existed before B4 remains byte-for-byte unchanged — no existing golden output was touched.

## Key files

| File | Role |
|---|---|
| `runtime/extract/Topology.hpp` | Defines `enum class Topology { Triangles, Lines, Points }` in `x3d::runtime::extract`. The entire subsystem is this one 8-line header. |
| `runtime/extract/RenderItem.hpp` | Includes `Topology.hpp`; `MeshData::topology` carries the classification for AoS geometry. |
| `runtime/extract/PackedMesh.hpp` | Includes `Topology.hpp`; `PackedMesh::topology` carries the classification for binary-slab geometry. |
| `runtime/extract/MeshBuilderLinesAndPoints.cpp` | Sets `topology` to `Lines` or `Points` in the B4 line/point branches (`IndexedLineSet`, `LineSet`, `PointSet`). |
| `runtime/extract/TextExtract.hpp` | Explicitly sets `mesh.topology = Topology::Triangles` to make the glyph-quad path unambiguous. |
| `runtime/extract/tests/mesh_builder_topology_test.cpp` | Primary acceptance suite for the B4 topology extension. |
| `runtime/extract/tests/mesh_builder_default_texcoords_test.cpp` | Confirms lines/points carry no implicit UV and that topology propagates through the texcoord path. |
| `runtime/extract/tests/text_extract_test.cpp` | Asserts `Topology::Triangles` on glyph-quad output. |

## Interfaces and seams

### Exposed interface

```cpp
// runtime/extract/Topology.hpp
namespace x3d::runtime::extract {
enum class Topology { Triangles, Lines, Points };
} // namespace x3d::runtime::extract
```

That is the complete public surface of this subsystem. There are no functions, no class members, no registration calls.

### Where the value lives on descriptors

`MeshData` (the AoS extraction result, defined in `runtime/extract/RenderItem.hpp`):

```cpp
Topology topology = Topology::Triangles; // B4: Triangles (default) / Lines / Points.
```

`PackedMesh` (the binary-slab geometry descriptor, defined in `runtime/extract/PackedMesh.hpp`):

```cpp
Topology topology = Topology::Triangles;
```

Both fields default to `Triangles`, so code written before B4 is unaffected.

### Seam points

- MeshBuilder → MeshData — `mesh_detail::buildMesh()` in `runtime/extract/MeshBuilder.cpp` builds the AoS mesh. Its line and point builder in `runtime/extract/MeshBuilderLinesAndPoints.cpp` sets `mesh.topology = Topology::Lines` in the `IndexedLineSet` and `LineSet` branches, and `mesh.topology = Topology::Points` in the `PointSet` branch. All other branches (T1/T2 composed sets, T4 analytic primitives, Text glyph quads) leave the default `Triangles`.
- An embedder supplying a `PackedMesh` fills `PackedMesh::topology`.
  `PackedMeshView::triangleCount()` uses this value, and consumers read it at
  draw time. [External geometry contract](extract-geometry.md#external-geometry)
- Consumer renderer — the renderer reads `MeshData::topology` (or `PackedMesh::topology`) and selects `GL_TRIANGLES`, `GL_LINES`, or `GL_POINTS`. The `RenderItem.hpp` header documents the exact shading-path selector the consumer must honor:
  ```
  topology != Triangles  OR  !hasNormals  =>  bind the UNLIT program,
                                               skip the normal-matrix and
                                               light uniforms, and disable
                                               GL_CULL_FACE.
  ```
  Additionally, the producer sets `solid = false` on every line and point mesh, so a consumer's existing cull-disable path (solid=false ⇒ no `GL_CULL_FACE`) covers line/point meshes without an extra branch; the topology check is the belt-and-braces guard.

## Related

- [Extract subsystem](extract.md)
- [Architecture](../../explanation/architecture.md)
