---
title: Gaussian splats
summary: How splat captures become X3D 4.1 GaussianSplats and how those reach the render feed, glTF, picking and the example renderers.
tags: [subsystem, extract, gaussian-splats, x3d-4.1]
updated: 2026-12-23
related:
  - extract.md
  - gltf-export.md
  - asset-import.md
  - ../examples/cpu-raster.md
  - ../examples/poc-renderer.md
  - ../../explanation/decisions/0121-splat-lod.md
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
| `runtime/extract/SplatLod.hpp`, `runtime/extract/SplatLod.cpp` | `SplatHierarchy` and `selectSplats`: merged splats for a view |
| `runtime/geometry/MeshBuilderLinesAndPoints.cpp` | Builds the point mesh and `SplatData` of a GaussianSplats node |
| `runtime/extract/SceneExtractor.cpp` | Emits one `RenderItem` per GaussianSplats placement |
| `runtime/geometry/GeometryBounds.cpp` | Bounds: each splat's 3-sigma extent |
| `runtime/scene/PickMesh.cpp` | Pointer picking against splat ellipsoids |
| `runtime/extract/GltfWriter.cpp` | `KHR_gaussian_splatting` primitives on export |
| `runtime/import/gltf/CgltfSource.cpp`, `runtime/import/ImportEmit.cpp` | `KHR_gaussian_splatting` primitives on import, as GaussianSplats nodes |
| `runtime/import/splats/SplatSource.cpp` | `.spz` and `.ply` captures on import |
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

## Level of detail

A renderer that wants fewer splats keeps a `SplatHierarchy` per splat mesh and
draws the meshes `selectSplats(placements, view)` returns in place of the
originals ([ADR-0121](../../explanation/decisions/0121-splat-lod.md)).

| Input | Meaning |
|---|---|
| `SplatLodPlacement` | The mesh, its hierarchy and the local-to-world matrix |
| `SplatLodView::pixels` | A merged splat whose one-sigma diameter exceeds this many pixels is split |
| `SplatLodView::budget` | The most splats over all placements of the call, which takes precedence over the threshold |

The result holds one mesh per placement, in order, with positions and
`SplatData`. A placement past the budget gets an empty one. Building the
hierarchy of a million degree-3 splats takes about 0.75 s and a cut to 400,000
about 0.13 s on one CPU core. Neither call keeps state or reads a clock.
Splats outside the view stay merged, so the budget goes to what the view holds.

A renderer whose camera moves every frame takes the same cut on the GPU
instead. It uploads the hierarchy once (`centres`, `extents`, `reaches`,
`parents`, `leaves`) and per view only `splatLodRows` of each placement. The
WebGPU and wgpu renderers share `examples/web/shaders/splats/cut.slang`, which
covers these steps:

| Pass | Result |
|---|---|
| `measure`, `settle` | The priority of each parent |
| `tally`, `refine`, seven times | The last node to split, eight bits at a time |
| `count`, `prefix`, `emit` | The kept nodes in order, smoothed and placed in the world |

A view that moves then costs the host under a millisecond, whatever the size of
the capture. For a million degree-0 splats and a budget of 400,000, the runtime's
cut with its upload kept a core busy for 0.2 s natively and 0.25 s in a browser.
The passes read every node. No hardware GPU has been timed.

The hierarchy takes 104 bytes per authored splat on the GPU plus 24 per RGB SH
coefficient, 488 MB for a million splats of degree 3. The largest binding is
then 384 MB. The renderers take the runtime's cut when the hierarchy exceeds
the device's limits.

| Consumer | Option |
|---|---|
| C hosts | [`x3d_splats_cut`, or `x3d_splats_parents` and `x3d_splats_lod_rows` for a cut on the GPU](../c-api/render-feed.md) |
| CPU rasterizer | [`--splat-lod PX COUNT`](../examples/cpu-raster.md) |
| Browser WebGPU | [`splatLod: { pixels, budget }`](../examples/webgpu.md#gaussian-splats) |
| Native wgpu host | [`--splat-lod PX COUNT`, `Session::splat_lod`](../examples/wgpu-host.md) |

The OpenGL example draws every splat.

## Capture files

The import library's `splats` backend reads these files as one GaussianSplats
node. They load wherever a model does: `importFile`, `x3d import`, Inline urls
and the C ABI ([Mesh import](asset-import.md)). `importSplats` takes bytes a host
fetched.

| Format | Read |
|---|---|
| 3D Gaussian Splatting `.ply` | Binary little-endian, `float` or `double` properties. Log scales, logit opacities, `rot_0` as w, `f_rest_*` grouped by channel. A file without `scale_2` (2D Gaussian Splatting) gives flat splats. |
| SuperSplat compressed `.ply` | `chunk` bounds, packed `vertex` words and the optional `sh` element |
| Niantic `.spz` | Versions 1 to 3 (gzip) and 4 (zstd), any number of fractional bits up to 30 |
| [`KHR_gaussian_splatting_compression_spz_2`](https://github.com/KhronosGroup/glTF/pull/2531) in glTF | The draft extension and its earlier name without `_2`, required or optional. The primitive's `POSITION` count must be the payload's. |

A `.ply` is a capture when its header declares splat properties. Any other
`.ply` is a mesh for the Assimp backend.

| Topic | Behaviour |
|---|---|
| Axes of `.ply` | Read as right, down, front (COLMAP) and given a half turn about X into X3D axes: centres, rotations and coefficients. The file does not record which way is up, so a scene may need a Transform. |
| Axes of `.spz` | Right, up, back unless the `SPZ_ADOBE_coordinate_system` extension names others. Mirrored axes change the values. Axes with Z up add a rotated Transform. |
| Axes of SPZ in glTF | The values as stored, as CesiumJS reads 3D Tiles. When the `POSITION` bounds match the payload only after a half turn about Y, it is turned (the writer kept right, up, back under left, up, front). |
| Spherical harmonics | Degrees 0 to 3. Degree 4 is left out with a warning. |
| Values that are not finite | The splat is dropped, with a warning that counts them |
| Damaged files | A count the file's bytes do not back, a truncated column or a bad stream is an import error before anything is allocated for it |
| Decoded size of `.spz` | At most 16 times the file (at least 16 MiB, at most 1 GiB), summed over a glTF file's payloads. Past it the import throws `ParseResourceLimitError`. |

The other SPZ extensions (safe orbit cameras, georeference, custom attributes)
and the antialiasing flag are ignored. Nothing writes these formats; `writeGlb`
exports uncompressed splats.

## glTF

| Direction | Behaviour |
|---|---|
| Export (`writeGlb`) | One point primitive per distinct mesh with `KHR_gaussian_splatting` (`kernel` `ellipse`, `colorSpace` from the node), `SCALE`, `ROTATION`, `OPACITY` and `SH_DEGREE_l_COEF_n` float attributes for every complete degree, `COLOR_0` as the fallback colour (linear, as glTF stores it). `GltfWriteReport::splats` counts them. |
| Import (glTF backend) | A point primitive with the extension and its required attributes becomes a GaussianSplats node (DEF/USE shared), and the document version becomes 4.1. `EmitReport::splats` counts them. Quantised attributes are read through their normalisation, and SPZ payloads as [above](#capture-files). |

## Picking and bounds

| Topic | Behaviour |
|---|---|
| Bounds | The union of each splat's axis-aligned 3-sigma box, unless `bboxSize` is authored |
| Pointer picking | The nearest entry into a splat's one-sigma ellipsoid (Mahalanobis distance 1); splats with zero scale or opacity are not hit. From the second pick on, boxes narrow the search ([Lazy pick index](system-pointing.md#lazy-pick-index)). `pointerEvents` FALSE leaves the node out; it is read on every pick. |
| Collision | Splats do not collide (no surface, as for PointSet) |

## Example renderers

| Renderer | Drawing |
|---|---|
| [CPU reference](../examples/cpu-raster.md) | `drawSplats` projects and filters the selected splats in `SplatRender.hpp`. |
| [Browser WebGPU](../examples/webgpu.md) and [native wgpu](../examples/wgpu-host.md) | Shared shaders project splats and composite them by tile. |
| [OpenGL PoC](../examples/poc-renderer.md) | Instanced quads from `projectSplats`. The fragment shader encodes `LIN_REC709_DISPLAY` to sRGB before blending. |

The CPU and both WebGPU hosts [blend in linear light](../../explanation/decisions/0120-linear-splat-blending.md)
and encode once per layer. All three also support
[optional splat LOD](../../explanation/decisions/0121-splat-lod.md).

## How it is tested

- `ctest -R x3d_extract_tests` (`gaussian_splats_test.cpp`): the RenderItem and `SplatData`, degree selection, clamping, field changes, DEF/USE, `visible`, `projectSplats`, bounds and picking.
- `ctest -R x3d_extract_tests` runs the extraction suites. The exported splat primitive and attributes are checked in `gltf_writer_geometry_test.cpp`.
- `ctest -R x3d_import` (`cgltf_source_test.cpp`): export, import and the emitted GaussianSplats node.
- `ctest -R x3d_import` (`splat_source_test.cpp`): files from the reference SPZ library and `@playcanvas/splat-transform` against their source values (centre, covariance and colour along six directions, in X3D axes), SPZ in glTF, Inline urls, and damaged files. `x3d_decode_fuzz` covers both formats.
- `examples/cpu_raster/tests/splat_render_test.cpp` and `examples/poc_renderer/tests/splat_gl_test.py` (the example renderers' ctest suites): the ellipse kernel, orientation, sorting and depth test in both renderers.

## Related specs and ADRs

- ISO/IEC 19775-1 v4.1 GaussianSplats component
- [KHR_gaussian_splatting](https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Khronos/KHR_gaussian_splatting)
- [Extraction pipeline](extract.md)
