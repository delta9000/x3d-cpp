---
title: Volume rendering
summary: How X3D §41 volume data and render styles reach the render feed, the reference evaluator and the example renderers.
tags: [subsystem, extract, volume-rendering]
updated: 2027-01-01
related:
  - extract.md
  - extract-textures.md
  - gltf-export.md
  - ../examples/cpu-raster.md
  - ../examples/poc-renderer.md
---

# Volume rendering

## Purpose

X3D §41 draws voxel data held in 3D textures through a chain of render
styles. The SDK turns each VolumeData, IsoSurfaceVolumeData and
SegmentedVolumeData placement into a RenderItem that carries everything a
renderer needs (the data kind, every texture resolved, the style tree with its
fields) and provides a reference evaluator of the §41 style equations.

## Key files

| File | Role |
|---|---|
| `runtime/extract/Volume.hpp` | `VolumeDesc`, `VolumeStyle`, `VolumeMaterial`, `volumeDescOf`, `isVolumeData`; iso value and style selection (`isoValues`, `isoStyleFor`), segment lookup (`segmentOn`, `segmentStyle`) |
| `runtime/extract/VolumeTrace.hpp`, `runtime/extract/VolumeTrace.cpp` | `prepareVolume` decodes the textures, `volumeTexCoord` maps a local point to texture coordinates and `traceVolume` evaluates one ray |
| `runtime/extract/SceneExtractor.cpp` | Emits one `RenderItem` per volume data placement and resolves its textures |
| `runtime/extract/SceneExtractorDelta.cpp` | Refreshes the volume descriptor on field changes |
| `runtime/extract/RenderPlacement.hpp` | `RenderItem::volume` holds the placement's `VolumeDesc` |
| `runtime/geometry/MeshBuilderPrimitives.cpp` | `tessellateBox` builds the volume box from `dimensions` |
| `runtime/geometry/GeometryBounds.cpp`, `runtime/scene/PickSystem.cpp` | Bounds and pointer picking against the box |
| `examples/cpu_raster/cpuraster/VolumeRender.hpp` | The CPU rasterizer reuses one `Tracer` per volume to cast a ray per pixel |
| `examples/poc_renderer/shaders/volume.frag`, `examples/poc_renderer/volume_gl.hpp` | OpenGL drawing: the same ray march in a fragment shader, and the style tree flattened to its uniforms |

## The render feed

A volume data node is its own placement: it needs no Shape. `SceneExtractor`
emits one RenderItem per path to it, so DEF/USE placements, `visible`, Switch
and LOD behave as for a Shape.

| `RenderItem` member | Value |
|---|---|
| `geometry.node` | The volume data node |
| `mesh` | The box of `dimensions`, centred on the local origin (bounds, culling, picking) |
| `material` | The default unlit material (no Appearance) |
| `volume` | `std::shared_ptr<const VolumeDesc>`; null on every other item |

A renderer draws the volume instead of the box mesh. Field changes on the node,
its styles or their textures reach the item: a style or texture field refreshes
`volume` (reported in `updatedMaterial`), `dimensions` re-emits the placement
with a new box, and a texture still loading is re-read until it arrives.

| `VolumeDesc` member | Meaning |
|---|---|
| `kind` | `Volume` (VolumeData), `IsoSurface` or `Segmented` |
| `dimensions` | The box size |
| `textures` | Every texture the node and its styles use, as resolved `TextureRef`s |
| `voxels`, `gradients`, `segmentIdentifiers` | Indices into `textures` (-1 when NULL) |
| `styles` | VolumeData: one style (the default OpacityMap when `renderStyle` is NULL or not a style). IsoSurfaceVolumeData: `renderStyle` in order. SegmentedVolumeData: the style per segment id |
| `contourStepSize`, `surfaceTolerance`, `surfaceValues` | IsoSurfaceVolumeData fields |
| `segmentEnabled` | SegmentedVolumeData field; `segmentOn(id)` is TRUE beyond its length |

`VolumeStyle` holds one style node: its `kind`, `enabled`, `surfaceNormals`
and the fields of that kind under their X3D names (texture fields are indices
into `VolumeDesc::textures`). ComposedVolumeStyle keeps its children in
`styles`; BlendedVolumeStyle keeps its `renderStyle` as the single entry of
`styles`. ShadedVolumeStyle's `material` is read into `VolumeMaterial`
(diffuse, specular and emissive colours, ambientIntensity, shininess,
transparency).

Volume texture coordinates are `(s, t, r) = p / dimensions + 0.5` for a local
point `p`: slices lie in XY planes and depth increases along +Z.

## The reference evaluator

`traceVolume(prepareVolume(desc), origin, direction, options, tMax)` casts a
volume-local ray and returns its colour with straight alpha.
`VolumeTraceOptions` carries the local-to-world matrix, the lights reaching the
volume (`LightDesc`), its fog (`fogOfItem`), the viewer's position and the
sample spacing. The ray samples once per voxel
spacing, applies the style chain to every sample and composites front to back
with opacity corrected for the step: `α = 1 − (1 − Og)^(step / spacing)`.
A ray segment takes at most 65,536 samples: a longer one widens its step to
fit, and the opacity correction uses the widened step.

| Data node | Per ray |
|---|---|
| VolumeData | The style chain on every sample; a ProjectionVolumeStyle projects the whole ray instead |
| IsoSurfaceVolumeData | A surface where the scalar crosses an iso value and the gradient magnitude exceeds `surfaceTolerance`; the crossing is interpolated within the step, its voxel colour is Cv with Ov = 1, and the surface's style applies. One value with a non-zero `contourStepSize` draws every value + k·step in [0, 1] (a step giving more than 256 surfaces, `VolumeDesc::kMaxIsoValues`, draws the authored value only); with several values the step is ignored. Styles by value index; in step mode the authored value takes the first style and the others the following ones in increasing iso order; the last style repeats |
| SegmentedVolumeData | The segment id is the first component of `segmentIdentifiers` (0-255, nearest texel); a disabled segment contributes nothing; an id beyond `renderStyle` uses the default OpacityMap. A texture sized unlike the voxels is ignored (every voxel is segment 0). A segment whose style is a ProjectionVolumeStyle is projected over its own voxels and composited behind the others |

| Style | Rule (Cv, Ov from the previous style; the first reads the voxel) |
|---|---|
| OpacityMap | The voxel components index the transfer function's S, T, R in order (missing ones 0); the texel gives L → (L, L, L, 1), LA → (L, L, L, A), RGB → (R, G, B, 1), RGBA. NULL: colour kept, opacity = the scalar (the 256-entry alpha ramp) |
| BoundaryEnhancement | `Og = Ov (retainedOpacity + boundaryOpacity |Δf|^opacityFactor)`, Δf the forward differences to the next voxel on each axis |
| Cartoon | n·V split into `colorSteps` intervals over [0, π/2]: the first is `orthogonalColor`, the last `parallelColor`, the others the HSV interpolation at the interval's midpoint angle (alpha linear). n·V < 0 is not drawn. The voxel's opacity is multiplied by the colour's alpha |
| Composed | Its styles in order |
| EdgeEnhancement | `Cg = Cv` if `|n·V| ≥ cos(gradientThreshold)`, else `Cv |n·V| + edgeColor (1 − |n·V|)` |
| Projection | MAX or MIN of the intensity (mean of the colour components) along the ray, AVERAGE its mean. With `intensityThreshold` > 0, MAX and MIN take the first local extremum past the threshold (LMIP); a level stretch counts only once the intensity turns back. RGB = intensity; alpha from the data, 1 without an alpha channel |
| SilhouetteEnhancement | `Og = Ov (silhouetteRetainedOpacity + silhouetteBoundaryOpacity (1 − |n·V|)^silhouetteSharpness)` |
| Shaded | lighting TRUE: `Cg = CE + Σ falloff (ambient + diffuse + specular)` with ambient `Iia CD Ca`, diffuse `Ii CD (N·L)`, specular `Ii CS (N·H)^(shininess·128)`, falloff the light's attenuation, radius and spot factor (`lightFalloff`); `Og = Ov (1 − transparency)`. The result is mixed with the fog by the sample's distance from the viewer (Table 17.5). No material: CD is the voxel colour, CS = CE = 0, Ca = 0. lighting FALSE: `Cg = CD`, without fog. `shadows` attenuates each light by the opacity between the sample and the light |
| ToneMapped | `Cg = Σ (cc warmColor + (1 − cc) coolColor)`, `cc = (1 + L·n) / 2`; opacity kept |
| Blended | `Cg = clamp(Cv w1 + Cb w2)`, `Og = clamp(Ov w1 + Ob w2)` with (Cb, Ob) the second `voxels` through `renderStyle` (the default OpacityMap when NULL). With no style before it, the volume's own voxels go through the default OpacityMap first, so Ov is their first component and not their alpha (§41.4.1). Weights: CONSTANT, ALPHA1 (Ov), ALPHA2 (Ob), ONE_MINUS_ALPHA1, ONE_MINUS_ALPHA2, TABLE (the transfer function's first component at (Ov, Ob); Ov when NULL) |

A part whose style is disabled is not drawn (§41.3.3): the whole VolumeData, the
voxels of a segment or the surface of an iso value. A disabled style on a
Blended style's second volume gives it colour and opacity 0. Within a composed
style, disabled stages are skipped. Normal and gradient
textures with fewer than three components use the implicit voxel gradient.

| Choice the spec leaves open | Behaviour |
|---|---|
| Scalar field and normal | The voxels' first component; its central-difference gradient per voxel step; normal = −normalised gradient. An iso `gradients` texture is the gradient, a style's `surfaceNormals` the normal (RGB mapped to [−1, 1]) |
| No gradient (homogeneous region) | The normal-based styles (Cartoon, EdgeEnhancement, SilhouetteEnhancement, lit Shaded, ToneMapped) leave colour and opacity unchanged |
| BoundaryEnhancementVolumeStyle `surfaceNormals` (X3D 4.1) | In the feed; the style's equation has no normal term, so the shared evaluation does not read it |
| Lighting frame | The volume's local frame (§41 defines V there); falloff and fog use the world position. Only a lit Shaded style has fog in its equation, so the others are not fogged |
| Shadow opacity | Through the first enabled OpacityMap of the chain, else the voxels' alpha. On an iso-surface, where Ov is 1, the alpha ramp of the data around it |
| phaseFunction | The node has no Henyey-Greenstein asymmetry parameter, so that phase function is isotropic and both values give the same result |
| IsoSurfaceVolumeData without styles | Surfaces in the voxel colour, opaque |

## Example renderers

| Renderer | Drawing |
|---|---|
| [CPU reference](../examples/cpu-raster.md) | `Tracer::trace` starts at reverse depth 1 and ends at the stored depth. A homogeneous endpoint with zero W supplies a direction for an unbounded ray. |
| [Browser WebGPU](../examples/webgpu.md) and [native wgpu](../examples/wgpu-host.md) | A shared shader ray marches the volume using the scene depth. |
| OpenGL PoC (`volume.frag`) | The same ray march per pixel over a full-viewport triangle, with the scene depth copied to a texture. Every volume texture is uploaded as a 3D texture (2D transfer and weight functions as one slice). Limits: 12 textures, 24 flattened style entries (a Blended that comes first takes two), 8 style chains (VolumeData style, iso styles or segments), 8 iso values, 8 lights, and no BlendedVolumeStyle inside a Blended style's `renderStyle`; beyond them the extra styles are dropped and a warning is printed |

## Bounds, picking and export

| Topic | Behaviour |
|---|---|
| Bounds | The box of `dimensions`, unless `bboxSize` is authored |
| Pointer picking | The box (a TouchSensor beside a volume sees hits on it) |
| glTF | Skipped (`GltfWriteReport::skippedVolumes`) |

## How it is tested

- `ctest -R x3d_extract_tests` (`volume_render_test.cpp`): the RenderItem and `VolumeDesc`, field-change refresh, the default OpacityMap, transfer functions, every style's equation, projection with LMIP, shadows, fog, disabled styles, iso-surfaces and iso style selection, segments, picking.
- `examples/cpu_raster/tests/volume_render_test.cpp` and `examples/poc_renderer/tests/volume_gl_test.py` (the example renderers' ctest suites): coverage of the box, depth against geometry in front of and inside a volume, projection, and in GL iso-surfaces, segments, Shaded lighting and EdgeEnhancement.

## Related specs and ADRs

- ISO/IEC 19775-1 v4.0 §41 Volume rendering component
- [Texture, material and light extraction](extract-textures.md) (3D textures, `volumeOf`)
- [Extraction pipeline](extract.md)
