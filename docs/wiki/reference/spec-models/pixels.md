---
title: Pixel models
summary: How pixel models predict colours from the clause equations, how a renderer's image is compared, and what each model leaves open.
tags: [reference, testing, conformance, spec-models, rendering]
updated: 2026-12-25
related:
  - index.md
  - rules.md
  - ../examples/cpu-raster.md
  - ../examples/poc-renderer.md
  - ../examples/webgpu.md
  - ../../explanation/decisions/0027-reference-lighting-evaluator.md
---

# Pixel models

A pixel model draws a random scene whose geometry is known in closed form, and
predicts the colour of sampled pixels from the clause's equations: the fragment
on the ray through a pixel's centre has one colour by §17.2.2. The renderer is
any program that takes `scene.x3d -o out.ppm -w 64 -H 64` and writes a binary
PPM. The harness and commands are on [Spec models](index.md); each model's
rules are on [Spec model rules](rules.md#pixel-models).

## Comparison

| Step | Rule |
|---|---|
| Case | One scene per case, drawn from `Random("<Model>:<seed>:<i>")`; a model-selected set of pixels in a 64 x 64 image |
| Prediction | A colour per sampled pixel, or none where the clause gives no single colour |
| Comparison | In 8-bit steps per channel after saturating at 1. A pixel differs when a channel is more than 1.02 steps from the prediction (quantisation and single-precision rounding) |
| Rule credit | A pixel checks a rule when the model with that rule falsified predicts a colour more than 2.5 steps away |
| Pixels checked | Predicted pixels, each counted once whatever number of rules it checks |
| Under a stated reading | Pixels that check at least one `reading` rule |
| Left open | Sampled pixels with no prediction |
| Difference | The case is shrunk by dropping lights, fog, colours, transforms and samples while a pixel still differs. The run prints the pixels, the rules they check, and any rule whose falsified colour the image shows |
| Self-check | Every rule must be checked by a pixel at which the image rejects the falsified colour |

Pixel rules are `determined` or `reading`. Where a clause leaves a colour
open the model predicts none.

`--tolerance STEPS` widens the 1.02 steps for a renderer with a fixed-point
stage, such as a GL driver that filters 8-bit textures or blends in an 8-bit
framebuffer, which rounds once more. It accepts values from 1.02 up to, not
including, the 2.5 steps a falsified rule must move a pixel to be credited. A
run at another tolerance says so in its summary line.

```text
ok   LitFace: 11250 pixels checked (1369 under a stated reading), 707 left open by the clause, 0 of 500 cases differ
ok   TexturedFace: 9041 pixels checked (1986 under a stated reading), 4920 left open by the clause, 0 of 500 cases differ
ok   LayoutRectangles: 39684 pixels checked (2104 under a stated reading), 791 left open by the clause, 0 of 500 cases differ
```

## Renderers

The [CPU rasterizer](../examples/cpu-raster.md) is the reference renderer
([ADR-0027](../../explanation/decisions/0027-reference-lighting-evaluator.md)):
`x3d_cpuraster_spec_pixels` and `x3d_cpuraster_spec_pixels_selfcheck` run every
pixel model against it at the default tolerance. The
[GL renderer](../examples/poc-renderer.md) runs the same cases under software GL
in these CTests (label `gl_pixel_models`):

| CTest | Models | Tolerance |
|---|---|---|
| `x3d_poc_spec_pixels_gl` | LitFace | 1.02 |
| `x3d_poc_spec_texture_pixels_gl` | TexturedFace | 1.52 |
| `x3d_poc_spec_layout_pixels_gl` | LayoutRectangles | 1.02 |
| `x3d_poc_spec_viewport_pixels_gl` | LayoutViewports, LayerViewports | 1.02 |
| `x3d_poc_spec_transparency_pixels_gl` | LayeredTransparency | 2.02, for rounding across two successive blends in an 8-bit framebuffer |
| `x3d_poc_spec_clip_fog_pixels_gl` | ClipPlanes, ScopedFog, AuthoredFogDepth | 1.02 |
| `x3d_poc_spec_pbr_pixels_gl` | PhysicallyLitFace | 1.52 |
| `x3d_poc_spec_environment_pixels_gl` | EnvironmentLitSquares | 1.52 |
| `x3d_poc_spec_curved_pixels_gl` | SpherePixels, CylinderPixels, ConePixels, CreasePixels | 1.02 |
| `x3d_poc_spec_volume_pixels_gl` | VolumeOpacity, VolumeSegments, IsoContour, VolumeNormals, CartoonBands, EdgeAndSilhouette, BlendedVolumes, ProjectedIntensity, WeightTables, BoundaryOpacity, ComposedStyles, IsoContours, ShadedVoxel | 1.02 |
| `x3d_poc_spec_background_pixels_gl` | BackgroundPanorama | 1.02 |
| `x3d_poc_spec_image_and_shader_pixels_gl` | PngTextureFormats, ShaderProgramSources | 1.52 |
| `x3d_poc_spec_texture_nodes_pixels_gl` | MultiTextureBlending, MaterialTextureMapping, VolumeTexture, NamedVolumeTexture, ProjectedCoordinates, ProjectedLight | 1.52 |

The [WebGPU renderer](../examples/webgpu.md#pixel-models) runs through
`mise run web-webgpu`. Where each set runs in CI is on [Gate system](../gates.md).

## LitFace

One flat IndexedFaceSet face under up to three lights, seen through a
Viewpoint, with a Background sky colour, an optional Fog and the
NavigationInfo headlight. Lights sit at the scene root, in a group of their
own, in a group that holds the shape's Transform, beside the Shape, or in a
group inside the shape's Transform, with and without a scaled, rotated
Transform of their own.

| Left open or not modelled | |
|---|---|
| No predicted colour | A pixel within a pixel and a half of the face's edge; a fragment at a light's radius, at `cutOffAngle` or at the fog range; the sky and a culled face while fog is on (§24.2.2.2 fogs objects); a specular term of 0 to the power 0 |
| Not generated | Textures, PhysicalMaterial, transparency, shadows, curved or many-faced geometry, colours and normals that vary across a face, non-uniform scale, OrthoViewpoint and non-square views, LocalFog, FogCoordinate, TextureProjector, EnvironmentLight |

## TexturedFace

One textured rectangle in a Transform, lit by at most one DirectionalLight.
The image is a PixelTexture of one to four components, up to 8 pixels a side,
in `Appearance.texture`, in `Material.diffuseTexture` or
`UnlitMaterial.emissiveTexture`, or in both. A Material may also carry
emissive, specular, ambient, shininess and occlusion textures. The scene
varies TextureProperties (boundary modes, filters, border colour), `repeatS`
and `repeatT`, a TextureCoordinate node with and without `texCoordIndex` or
the default coordinates, a TextureTransform, Color and ColorRGBA nodes,
`transparency`, `alphaMode` and `alphaCutoff`.

| Left open or not modelled | |
|---|---|
| No predicted colour | A filter the scene does not name, or DEFAULT, FASTEST or NICEST, unless the nearest pixel and the average of its neighbours agree and the texture is clearly enlarged; a texture neither clearly enlarged nor clearly reduced under two different filters; a nearest sample within 0.05 screen pixels of a texture pixel's edge; `alphaMode` AUTO with alpha from a texture, a border colour or a ColorRGBA node; a MASK alpha at the cutoff; a blended colour above 1; a pixel near the face's edge |
| Not generated | ImageTexture and MovieTexture, mipmap filters and `generateMipMaps`, anisotropy, `borderWidth`, texture colour spaces, more than one face. MultiTexture, mapping names, normal textures and 3D textures have [models of their own](#multitextureblending) |

## LayeredTransparency

Five partially overlapping planar quads sit at distinct view depths. The
scene shuffles their declaration order and varies opacity, diffuse texture
alpha, constant vertex RGBA and MASK cutoff. The quads have constant lit
colour under a facing DirectionalLight.

The generated cases use explicit alpha modes and distinct depths.

## ClipPlanes, ScopedFog and AuthoredFogDepth

`ClipPlanes` predicts unlit rectangles clipped by two translated and nested
planes using §11.2.4.2–§11.2.4.4 and §11.4.1. It samples the intersection,
a disabled plane and a sibling rectangle outside the clip scope. It reads
the normal as pointing into the retained half-space. Samples stay clear of
plane boundaries. Clipping the background lies outside the model's coverage.

`ScopedFog` uses §24.2.2.3–§24.2.2.5, §24.4.4 and §17.2.2.3 Table 17.5 for
the choice of local or global fog and a distance-based colour blend. It
checks a nested `LocalFog` in a uniformly scaled hierarchy, linear and
exponential fog, and the untinted background with global fog inactive.
Background pixels under active global fog are left open because the
distance formula gives no depth for the background. Under the stated reading,
an enabled local node with zero range produces a clear volume and a local
node with `enabled FALSE` permits outer fog to contribute.

`AuthoredFogDepth` samples the barycentric interpolation of authored depths
on an orthographic triangle. It checks the padding and truncation of
`FogCoordinate.depth` under §24.4.3 and uses the stated reading that the
normalized depth gives the amount of fog colour directly.

## PhysicallyLitFace

One IndexedFaceSet quad with PhysicalMaterial and explicit texture tangents,
viewed through a perspective camera. The quad is illuminated by one white
DirectionalLight or by its emission alone. Each texture is a one-texel
PixelTexture, which gives the same sample throughout the quad. The model
uses the reference consumers' sRGB workflow for base and emissive texture
RGB and for the output colour.

Pixels with fractional alpha under AUTO are left open. The test varies
effective roughness from about 0.56 to 1 to keep the brightest highlights
below saturation while checking BLEND. [glTF 2.0 Appendix B](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#appendix-b-brdf-implementation) describes the BRDF.

## EnvironmentLitSquares

Nine tilted squares with Material or PhysicalMaterial in two groups, seen
through a Viewpoint of any orientation, under one or two EnvironmentLights
(X3D 4.1 draft §17.4.2) at the scene root or in a group. The diffuse part comes
from `diffuseCoefficients`, from a cube of PixelTextures one to three pixels a
side, or from both; the specular part from a cube of six colours. The draft
gives no lighting equation, so the rules on the size of each term are readings
of its references (finding ENVIRONMENT-LIGHT-IRRADIANCE).

| Left open or not modelled | |
|---|---|
| No predicted colour | A reflected ray near an edge of the specular cube |
| Not generated | `shadows`, `origin`, generated and image cube maps, mipmaps, textured materials, occlusion, curved surfaces |

## Texture descriptors

Four models use a quad and texture samples with known byte colours.

| Model | Clauses | Predictions |
|---|---|---|
| MultiTextureStages | §18.4.3, §18.4.5 | ADD followed by default MODULATE; both stages share one TextureCoordinate and apply different transforms |
| GeneratedTextureCoordinates | §18.4.8 | SPHERE, SPHERE-LOCAL, CAMERASPACENORMAL, CAMERASPACEPOSITION, COORD and COORD-EYE on a translated quad with a rolled camera |
| ProjectedTexture | §42.3.1, §42.4.1, §42.4.2 | Perspective and parallel bounds, near and far distance, scoping, enabled state and perspective up vector |
| CubeMapOrientation | §34.2.4, §34.2.5 | An authored three-dimensional direction selects one of six solid cube faces |

The parallel projector reads `fieldOfView` as minimum X, minimum Y,
maximum X and maximum Y in its frame. The cube model verifies horizontal
faces under the Background panorama convention. The horizontal axis
lines in Figure 34.1 suggest a different assignment. See
`TEX-PARALLEL-PROJECTOR-BOUNDS` and `TEX-CUBE-HORIZONTAL-FACE-READING`.

Nearest samples very close to a texel boundary are left open. The
projector samples use square images and a direction along negative Z.
Cube images are solid to isolate face selection. The generated-coordinate
cases cover flat normals and the six modes listed above.

## MultiTextureBlending

A quad under one to three MultiTexture stages of one texel each, with every
mode, source and function, two-part modes, `color`, `alpha` and lists shorter
than the stages. Half of the cases blend the result over the background, which
shows its alpha.

| Left open or not modelled | |
|---|---|
| No predicted colour | A colour that depends on something §18.4.3 leaves out: the alpha of the modes that give RGB only, the alpha of source SPECULAR or of COMPLEMENT, saturation between two stages |
| Not generated | Coordinates and transforms per stage (MultiTextureStages has them), a MultiTexture in a material field |

## MaterialTextureMapping

A quad with a Material, PhysicalMaterial or UnlitMaterial whose texture fields
each hold a 2 x 2 image or none. Mapping names match one, several or none of
up to three coordinate nodes and three transforms (§12.2.4). Normal textures
check the tangents of the coordinates they use and `normalScale`.

| Left open or not modelled | |
|---|---|
| No predicted colour | A sample within 0.02 of a texel's edge |
| Not generated | 3D and cube map textures, authored Tangents, a specular tint or back material |

## VolumeTexture, NamedVolumeTexture and ProjectedCoordinates

A quad cuts through a volume of up to 4 x 4 x 4 texels in a PixelTexture3D or
a ComposedTexture3D, at 3D, 4D or default coordinates, with a
TextureTransform3D or TextureTransformMatrix3D, the repeat fields and the
boundary modes of TextureProperties. `NamedVolumeTexture` draws the same scenes
with ImageTexture3D (an NRRD file) and with mapping names that pick one of two
coordinate nodes and transforms. `ProjectedCoordinates` gives a
TextureCoordinate4D a fourth component that varies over the quad, for a
PixelTexture3D or a PixelTexture, and divides at each pixel (a stated reading).

| Left open or not modelled | |
|---|---|
| No predicted colour | A nearest sample within 0.03 texels of a texel's edge; without a named filter, texels around the sample that differ; within half a texel outside a CLAMP_TO_BOUNDARY volume |
| Not generated | A 3D texture as a MultiTexture stage, alpha, the row order of a volume file, default R over a solid's depth |

## ProjectedLight

A TextureProjector or TextureProjectorParallel lights a quad from the side,
past a small box on its axis. The model predicts the texel, `color`,
`intensity`, `ambientIntensity`, `shadows` and `shadowIntensity`.

| Left open or not modelled | |
|---|---|
| No predicted colour | Within 0.04 units of the shadow's edge; near the edge of the projection or of a texel |
| Not generated | Specular terms, PhysicalMaterial, the roll of a parallel projection, several projectors. ProjectedTexture has bounds, near and far distance and scope |

## BackgroundPanorama

One bound Background or TextureBackground and nothing else, seen through a
Viewpoint: sky and ground bands, up to six images of one
to four components given by url or by texture node, `transparency` over a lower
layer, a bound Fog, and translated, rotated and scaled ancestors of the node
(§24.2.1, §24.3.1). An image is four solid quadrants, so its place and
direction can be told apart.

| Left open or not modelled | |
|---|---|
| No predicted colour | A ray within a texel of a quadrant's or a face's edge; a ray at the angle where a band's colour jumps |
| Not generated | Decreasing or too few angles, MovieTexture, MultiTexture and generated faces, a USE'd background, geographic ancestors |

## LayoutRectangles

One to three `LayoutLayer` nodes in a `LayerSet`, each with up to two nested
`LayoutGroup` nodes and an emissive `Rectangle2D`, optionally inside a
`Transform` or `ScreenGroup`. The first layer is a grey backdrop covering the
image so every pixel has a predicted colour. `LayoutViewports` gives some of the
layers and groups a `viewport` that clips them.

| Left open or not modelled | |
|---|---|
| No predicted colour | A pixel centre within 0.3 pixels of a rectangle's edge |
| Not generated | `ScreenFontStyle`, `ORTHO` viewports other than the default `OrthoViewpoint`, `ImageTexture`, `Text`, rotated `Transform`s |

## LayerViewports

One to four `Layer` nodes in a `LayerSet` over a grey backdrop, each filled
with one colour and clipped by its own `viewport` and by up to two nested
`Viewport` nodes. `order` can leave a layer out or name one that does not
exist.

| Left open or not modelled | |
|---|---|
| No predicted colour | A pixel centre within a pixel of a clip edge, since a renderer can place the edge on a whole pixel |
| Not generated | How a view is scaled into its clip rectangle ([ADR-0035](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md)), an `order` that repeats a layer, content outside the `LayerSet`, `pickable`, edits at run time |

## Curved geometry and crease shading

`SpherePixels`, `CylinderPixels`, and `ConePixels` intersect orthographic rays
with the mathematical surfaces in §13.3.2, §13.3.3, and §13.3.7. Each scene
turns the primitive to expose different surfaces. The model compares cap and
side visibility, the negative-Z texture seam, the wrap direction, and upright
cap textures. A steady ambient contribution makes texture changes visible.
A weaker directional contribution checks the diffuse dot product (§17.2.2.5)
and keeps the error from tessellating the curved surface small.

The model leaves pixels near a silhouette, part boundary, texture transition,
pole, or apex open where a tessellation can change the sampled surface or
texel. It compares the visible sides of the seam away from those transition
pixels. `CreasePixels` exercises `IndexedFaceSet.creaseAngle` on either side of
the angle between its two faces (§11.2.3).

## PngTextureFormats

One generated PNG is sampled as an ImageTexture and as a face of a
ComposedCubeMapTexture. The model checks grayscale and RGB, with and without
alpha channels or transparency keys, and grayscale and chromatic palettes
with and without transparency tables. It compares the resulting colour
over a known background. The generated images have one texel, so the
comparisons isolate channel and opacity semantics in §18.2.2 and §34.2.3.
JPEG, video and other image formats need separate fixtures.

## ShaderProgramSources

Two ProgramShader shapes combine separate vertex and fragment stages. Each
uses a relative text file for one stage and an inline URL for the other.
The third shape has invalid fragment source and displays its fallback
material. The model checks pixels for stage assembly, source forms,
custom field uniform binding, texture sampling by the shader and fallback
(§31.4.6, §31.4.8, §31.2.2.5, §18.2.5, §31.2.3.2, §31.2.2.6).
The GL run also submits the supplied vertex program to a shader compiler.

## Volumes

`VolumeOpacity` compares the endpoints of a two-texel transfer function,
a transparent transfer function, and disabled top-level styles
(§41.3.3, §41.4.7). `VolumeSegments` exercises the render style selected
by the voxel's segment and checks default and explicit segment masks
(§41.4.9). `IsoContour` checks a single isovalue crossing a ramp and the
absence of a surface outside the data range or below the configured
gradient tolerance (§41.4.6). `VolumeNormals` uses a directional light
with the tone mapping equation to check the RGB to XYZ mapping, ignored
alpha and fallback on insufficient components. The signed encoding is
a stated reading (§41.2.2.2.2, §41.4.12).

`BlendedVolumes`, `CartoonBands` and `EdgeAndSilhouette` predict the colours of
the blended, cartoon, edge and silhouette styles (§41.4.1, §41.4.3, §41.4.5,
§41.4.11). `ProjectedIntensity` stacks slabs of equal voxels and predicts MAX,
MIN and AVERAGE; under an `intensityThreshold` the first maximum is the first
value the ray falls from (§41.4.8, finding `VOL-LMIP-LEVEL-STRETCH`).

Five models stack and combine styles on volumes whose first visible sample
hides the rest:

| Model | Clauses | Predictions |
|---|---|---|
| WeightTables | §41.4.1 | One weight of a BlendedVolumeStyle from a table, and the style on its own voxels, on and off |
| BoundaryOpacity | §41.4.2 | Where a BoundaryEnhancementVolumeStyle leaves a ramp visible, by its three factors, and that `surfaceNormals` changes nothing |
| ComposedStyles | §41.4.4, §41.4.9 | Transfer functions and edge enhancements in sequence, nested and disabled, on a whole volume or by segment |
| IsoContours | §41.4.6, §41.3.3 | The nearest visible of several surfaces: `contourStepSize`, the style of each, disabled styles, `gradients` |
| ShadedVoxel | §41.4.10 | The lighting equation with materials, light scope and attenuation, fog and shadows |

Partial opacities are left out: they build up along the ray by a step the
clause leaves to the browser. `ShadedVolumeStyle.phaseFunction` has no check,
since the node has no asymmetry parameter to tell its two values apart.

## ShadowedFace and GaussianSplats

`ShadowedFace` checks hard shadows (§17.2.2.8) at two receiver points whose
paths to the light are known, and `GaussianSplats` the filtered footprint and
opacity of one splat on the optical axis ([ADR-0116](../../explanation/decisions/0116-mip-splatting.md)).
`SplatHarmonics` checks the colour that spherical harmonics up to degree 3 give
one round splat from random directions, under turned nodes and turned splats.
Their scenes are described with their rules on [Spec model rules](rules.md#pixel-models).

## Related

- [Spec models](index.md) and [Spec model rules](rules.md)
- [CPU rasterizer](../examples/cpu-raster.md), [GL renderer](../examples/poc-renderer.md)
  and [WebGPU renderer](../examples/webgpu.md)
- [ADR-0027: Reference lighting evaluator](../../explanation/decisions/0027-reference-lighting-evaluator.md)
