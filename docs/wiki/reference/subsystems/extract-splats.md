---
title: Gaussian splats
summary: How X3D 4.1 GaussianSplats reach the render feed, glTF, picking and the example renderers.
tags: [subsystem, extract, gaussian-splats, x3d-4.1]
updated: 2026-12-13
related:
  - extract.md
  - gltf-export.md
  - asset-import.md
  - ../examples/cpu-raster.md
  - ../examples/poc-renderer.md
---

# Gaussian splats

## Purpose

X3D 4.1 GaussianSplats stores a field of 3D Gaussians with the
KHR_gaussian_splatting ellipse kernel: per splat a centre, a linear scale along
its principal axes, a unit quaternion orienting those axes, a linear opacity and
real spherical-harmonic colour coefficients of degree 0 to 3. The SDK turns each
placement into a RenderItem, gives renderers a sorted screen-space form, reads
and writes the glTF extension, and picks splats.

## Key files

| File | Role |
|---|---|
| `runtime/geometry/Splats.hpp` | `SplatData`, `splatColor` (spherical harmonics along a direction), `splatCovariance`, `raySplat` |
| `runtime/extract/SplatProjection.hpp` | `projectSplats`: sorted screen-space splats for a camera |
| `runtime/geometry/MeshBuilderLinesAndPoints.cpp` | Builds the point mesh and `SplatData` of a GaussianSplats node |
| `runtime/extract/SceneExtractor.cpp` | Emits one `RenderItem` per GaussianSplats placement |
| `runtime/geometry/GeometryBounds.cpp` | Bounds: each splat's 3-sigma extent |
| `runtime/scene/PickSystem.cpp` | Pointer picking against splat ellipsoids |
| `runtime/extract/GltfWriter.cpp` | `KHR_gaussian_splatting` primitives on export |
| `runtime/import/gltf/CgltfSource.cpp`, `runtime/import/ImportEmit.cpp` | `KHR_gaussian_splatting` primitives on import, as GaussianSplats nodes |
| `examples/cpu_raster/cpuraster/SplatRender.hpp` | CPU reference drawing |
| `examples/poc_renderer/shaders/splat.vert`, `splat.frag` | OpenGL drawing |

## The render feed

A GaussianSplats node is its own placement: it needs no Shape or Appearance.
`SceneExtractor` emits one RenderItem per path to it, like a Shape, so DEF/USE
placements share one mesh, `visible`, Switch and LOD apply, field changes
rebuild the mesh, and `castShadow` is carried.

| `RenderItem` / `MeshData` member | Value |
|---|---|
| `geometry.node` | The GaussianSplats node |
| `material` | The default unlit material (no Appearance) |
| `mesh->topology` | `Topology::Points` |
| `mesh->positions` | Splat centres, in the node's local frame |
| `mesh->colors` | Degree-0 colour `0.5 + 0.2820948 * coefficient`, clamped to [0, 1], with the opacity as alpha |
| `mesh->splats` | `SplatData`, parallel to `positions` |

A consumer that does not draw splats draws a coloured point cloud from the
positions and colours, the fallback the glTF extension describes.

| `SplatData` member | Meaning |
|---|---|
| `scales` | Linear scales; negative values clamp to 0 |
| `rotations` | Orientations as unit quaternions (x, y, z, w), normalised from the authored values |
| `opacities` | Opacities clamped to [0, 1] |
| `shDegree` | The highest degree whose coefficients are all present (0 to 3) |
| `sh` | `(shDegree + 1)²` coefficients per splat, splat-major; coefficient `l*l + n` is `sphericalHarmonicsDegree<l>Coef<n>` |
| `linearColor` | `colorSpace` is `LIN_REC709_DISPLAY` |

The splat count is the length of the shortest of `positions`, `scales`,
`orientations`, `opacities` and `sphericalHarmonicsDegree0Coef0`; extra values
are ignored. A node with none of one of these draws nothing. A degree above 0
is used only when it and every lower degree have a value for each splat.

## Screen space

`projectSplats(items, view, projection, width, height)` returns
`ProjectedSplat` records for the RenderItems that carry splats, sorted back to
front by distance from the eye across all items (the `cameraDistance` order).
Each holds the centre in pixels (GL convention, origin bottom-left), its NDC
depth, the inverse 2D covariance (conic), a 3-sigma radius in pixels, and the
colour seen along the view direction with the opacity.

| Step | Rule |
|---|---|
| Covariance | `M R S Sᵀ Rᵀ Mᵀ`, M the placement's upper 3x3, then the view rotation |
| Projection | Affine (EWA) approximation with the perspective Jacobian at the centre, plus 0.3 px² on the diagonal |
| Colour | Spherical harmonics along the eye-to-centre direction rotated into the node's frame (the placement's normalised axes); negative channels clamp to 0, the result to 1 |
| Culling | Splats behind the eye, outside the depth range, off screen or without a finite projection are left out |

The OpenGL example draws a quad extending `radius` pixels from the centre.
It uses `alpha = min(0.99, opacity * exp(-0.5 dᵀ C d))` and discards fragments
beyond three sigma or below 1/255 alpha. Splats follow transparent surfaces
with depth testing enabled and depth writes disabled.

## glTF

| Direction | Behaviour |
|---|---|
| Export (`writeGlb`) | One point primitive per distinct mesh with `KHR_gaussian_splatting` (`kernel` `ellipse`, `colorSpace` from the node), `SCALE`, `ROTATION`, `OPACITY` and `SH_DEGREE_l_COEF_n` float attributes for every complete degree, `COLOR_0` as the fallback colour. `GltfWriteReport::splats` counts them. |
| Import (glTF backend) | A point primitive with the extension and its required attributes becomes a GaussianSplats node (DEF/USE shared), and the document version becomes 4.1. `EmitReport::splats` counts them. Quantised attributes are read through their normalisation. |

## Picking and bounds

| Topic | Behaviour |
|---|---|
| Bounds | The union of each splat's axis-aligned 3-sigma box, unless `bboxSize` is authored |
| Pointer picking | The nearest entry into a splat's one-sigma ellipsoid (Mahalanobis distance 1); splats with zero scale or opacity are not hit. `pointerEvents` FALSE leaves the node out; it is read on every pick. |
| Collision | Splats do not collide (no surface, as for PointSet) |

## Example renderers

| Renderer | Drawing |
|---|---|
| [CPU reference](../examples/cpu-raster.md) | `drawSplats` projects and filters the selected splats in `SplatRender.hpp`. |
| [Browser WebGPU](../examples/webgpu.md) and [native wgpu](../examples/wgpu-host.md) | Shared WGSL projects splats and composites them by tile. |
| [OpenGL PoC](../examples/poc-renderer.md) | Instanced quads from `projectSplats`. The fragment shader encodes `LIN_REC709_DISPLAY` to sRGB before blending. |

The CPU and both WebGPU hosts [blend in linear light](../../explanation/decisions/0120-linear-splat-blending.md)
and encode once per layer. The CPU and browser also support
[optional splat LOD](../../explanation/decisions/0121-splat-lod.md).

## How it is tested

- `ctest -R x3d_extract_tests` (`gaussian_splats_test.cpp`): the RenderItem and `SplatData`, degree selection, clamping, field changes, DEF/USE, `visible`, `projectSplats`, bounds and picking.
- `ctest -R x3d_extract_tests` runs the extraction suites. The exported splat primitive and attributes are checked in `gltf_writer_geometry_test.cpp`.
- `ctest -R x3d_import` (`cgltf_source_test.cpp`): export, import and the emitted GaussianSplats node.
- `examples/cpu_raster/tests/splat_render_test.cpp` and `examples/poc_renderer/tests/splat_gl_test.py` (the example renderers' ctest suites): the ellipse kernel, orientation, sorting and depth test in both renderers.

## Related specs and ADRs

- ISO/IEC 19775-1 v4.1 GaussianSplats component
- [KHR_gaussian_splatting](https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Khronos/KHR_gaussian_splatting)
- [Extraction pipeline](extract.md)
