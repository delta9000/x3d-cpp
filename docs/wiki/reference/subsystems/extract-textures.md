---
title: Texture, material and light extraction
summary: Texture descriptor extraction, material system, light extraction, and the asset-resolver seam used by rendering consumers.
tags: [subsystem, extract, textures, materials, lights, asset-resolver]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - extract.md
  - ext-firewall.md
---

# Texture, material and light extraction

## Purpose

The extractor turns Appearance, material, texture and light nodes into descriptors for renderers.
In `MaterialSystem.cpp`, `materialOf()` selects the material model and fills a `MaterialDesc`.
The material's own colour texture takes precedence over `Appearance.texture`.

## Behavior

- In `TextureExtract.cpp`, `matsys::refOf()` builds each texture reference with its sampler state.
  The extractor adds §18.4.8 procedural coordinate generation descriptors
  (`texCoordGenOf()`), bakes §18.4.10 UV transforms across coordinate sets
  (`planTextureCoordinateBake()` and `bakeTextureCoordinates()`), and resolves decoded pixels through the
  consumer's `TextureResolver` callback.
- Lights: `LightSystem::collect(scene)` walks the scene graph, accumulates the world transform fresh along every path (never reads the shared `world_` table, which is first-path-only), and returns a `std::vector<LightDesc>` with all active lights world-resolved. `LightSystem::collectProjectors` runs the same walk for TextureProjector/TextureProjectorParallel and returns `ProjectorDesc` values (`SceneExtractor::projectors()` resolves their textures); `collectEnvironmentLights` does the same for X3D 4.1 EnvironmentLight (`SceneExtractor::environmentLights()`).

The subsystem is intentionally IO-free: it never loads image bytes, opens files, or calls network APIs. (The SDK as a whole does open local files on the parse path — `parseFile` — but nothing in texture extraction does.) `AssetResolver.hpp` defines the seam type (`std::function`) that a consumer plugs in to supply bytes; `TextureResolver.hpp` defines the narrower, decoded-pixel variant used by `TextureExtract`.

## Key files

| File | Role |
|---|---|
| `runtime/extract/MaterialSystem.hpp`, `runtime/extract/MaterialSystem.cpp` | `materialOf()` and `texturesOf()` select material properties and texture slots, including the Appearance fallback. |
| `runtime/events/TextureExtract.hpp`, `runtime/events/TextureExtract.cpp` | Materials, shaders, lights, backgrounds and volumes share `matsys::refOf()`. The same module handles samplers, UV generation, texture transforms and pixel resolution. |
| `runtime/geometry/TextureTransform2D.hpp` | Pure-math §18.4.10 UV transform: `TextureTransform2DParams`, `applyTextureTransform()`, `isIdentityTextureTransform()`, `makeTextureTransform3x3()`. Also hosts `BoundaryMode`, `MagFilter`, `MinFilter`, `ExtendedSamplerParams`, `TexCoordGenMode`, `TexCoordGenDesc`. No node or scene-graph includes. |
| `runtime/geometry/TextureResolver.hpp` | Seam type: `TextureResolver` (`std::function<TexturePixelResult(const std::string&)>`), `TexturePixelResult` / `TexturePixels` / `TextureResolveStatus`, `makeNullTextureResolver()`. |
| `runtime/extract/LightSystem.hpp`, `runtime/extract/LightSystem.cpp` | `LightSystem::collect(scene)` — scene walk → `std::vector<LightDesc>`, world-resolved; per-path transform re-accumulation to handle USE'd lights under multiple transforms. |
| `runtime/extract/EnvironmentLight.hpp` | X3D 4.1 EnvironmentLight: `EnvironmentLightDesc`, `environmentDirection()`, `irradianceDirection()`, `cubeFacesOf()`, `projectIrradiance()`, `irradianceCoefficients()`, `evalIrradiance()`. |
| `runtime/AssetResolver.hpp` | Generic IO seam: `AssetResolver` (`std::function<AssetResult(url, AssetKind)>`), `AssetResult`, `AssetStatus`, `AssetKind`. Two invocation contracts: render-time (Pending allowed) vs parse-time/SYNC (Pending is incoherent). |
| `runtime/events/GeneratedCubeMapSystem.hpp` | §34.4.2 runtime half of GeneratedCubeMapTexture: resets `update` NEXT_FRAME_ONLY to NONE at the start of the tick after the frame that drew it, as an event ([ADR-0060](../../explanation/decisions/0060-generated-cube-maps-local-frame.md)). Attached by `attachStandardRuntime`. |
| `runtime/events/RenderedTextureSystem.hpp` | §18.4.7 RenderedTexture (X3D 4.1) draw schedule and file-output series per tick, and `isActive` ([ADR-0086](../../explanation/decisions/0086-rendered-texture-scenes.md)). Attached by `attachStandardRuntime`. |
| `runtime/scene/RenderedTextureScope.hpp` | `rendered::collect`, `isSceneField`, `sceneOfPath`: a RenderedTexture's `children` as a separate scene, skipped by the render, light, LocalFog, pick and binding walks. |
| `runtime/events/TextureProjectorSystem.hpp` | §42 `aspectRatio` output: emits width/height for a PixelTexture projector texture, or the reported width/height of an ImageTexture or MovieTexture, on load and when the texture or its size changes ([ADR-0061](../../explanation/decisions/0061-texture-projectors-as-lights.md)). Attached by `attachStandardRuntime`. |
| `runtime/geometry/RenderItem.hpp` | Defines `TextureRef`, `MaterialDesc`, `LightDesc` and `SamplerParams`. Includes `TextureTransform2D.hpp`. |
| `runtime/geometry/RenderItemMesh.hpp` | `MeshData` holds the texture coordinate sets used for UV transforms. |

## Interfaces and seams

### Exposed interface

Material

```cpp
// namespace x3d::runtime::extract
MaterialDesc materialOf(const X3DNode *appearance);
std::vector<TextureRef> texturesOf(const X3DNode *appearance);
```

- `materialOf()` is the primary entry point.
- It returns a `MaterialDesc` whose `model` field is one of
  `MaterialModel::{Phong, Physical, Unlit}`.
- `textures` on the returned descriptor carries `TextureRef` entries with
  slots (`TextureRef::Slot::{BaseColor, Diffuse, Emissive, Normal, Occlusion,
  MetallicRoughness, Specular, Shininess, Ambient}`), sources
  (`TextureRef::Source::{Url, Inline, Movie, Multi, Cube, Buffer, Tex3D}`),
  and fully-populated sampler state.
- `Multi` refs retain ordered stages and their §18.4.3 mode, source, function,
  color, and alpha controls; material slots still expose stages as separate
  refs.
- A panorama face can carry the `Multi` ref intact.
- `load=FALSE` on a URL texture yields no URL candidates for a resolver.
- 3D textures (§33, `X3DTexture3DNode` family; T3D-1) surface as
  `Source::Tex3D` (appended last in the enum so no existing value shifts).
- `PixelTexture3D` carries an inline `Texture3DDesc{width, height, depth,
  numComponents, texels}` decoded from its `image` MFInt32 by
  `pixelTexture3DDesc` (MSB-first component unpack,
  `numComponents` clamped to [0,4], allocation and pixel loop bounded by the
  voxel tokens actually present, never the header's claimed size — the same
  ownership/immutability rules as the 2D `SFImage` for `PixelTexture`).
- `ComposedTexture3D` carries `tex3dSlices`, one 2D `TextureRef` per `texture`
  child (reusing the 2D `refOf` path), with `tex3d.depth` = slice count; its
  width/height resolve only once the consumer decodes those slices.
- `repeatR` is surfaced on `TextureRef::repeatR` and
  `ExtendedSamplerParams::{repeatR, boundaryModeR}`.
- `ImageTexture3D` is a `Source::Tex3D` ref with a `url` (none when
  `load` is FALSE). `resolveTextureRefs()` resolves it like any url, and the
  `TextureResolver` decodes the file to a volume: `TexturePixels::depth`
  slices stored one after another (DDS, NRRD, DICOM and .vol volumes through the bundled
  decode backends, see [Image decoding](system-texture-decode.md)). It also
  resolves each `ComposedTexture3D` slice.
- `TextureRef::texture3DMatrix` is the appearance's §33.4.4
  TextureTransform3D (`-C x S x R x C x T`) or §33.4.5
  TextureTransformMatrix3D (its field transposed: the translation is in the
  fourth row), picked from a MultiTextureTransform by the ref's
  channel (else its first 3D child); identity without one.
  `enrichTextureRefs()` sets it on Tex3D refs and stages.
- `MeshData::texcoords3` holds the authored TextureCoordinate3D (or
  TextureCoordinate4D divided by w) per emitted position, through
  `texCoordIndex` like 2D coordinates, for the indexed and non-indexed face
  sets and ElevationGrid/GeoElevationGrid; `texcoords` keeps their (s, t).
  `texcoordSets3` holds those of each child of a MultiTextureCoordinate, empty
  for a child without 3D coordinates; without it `texcoords3` serves every
  channel.
- `MeshData::texcoordWeights` holds the fourth component of a
  TextureCoordinate4D per emitted position when it varies within a face, and is
  empty otherwise. The coordinates are divided by it already, which is exact at
  the vertices only: interpolate coordinate × weight and the weight, then
  divide (`texcoordBarycentric` in `runtime/geometry/RenderItemMesh.hpp`).
  `texcoordSetWeights` holds one list for each of `texcoordSets`.

`runtime/events/Texture3D.hpp` is what a renderer needs to draw one:

| Function | Result |
|---|---|
| `volumeOf(ref)` | The RGBA8 `Volume3D` (width x height x depth, x fastest) of a PixelTexture3D, ImageTexture3D or ComposedTexture3D ref; nullopt while a file or slice is pending, or when the texels present are fewer than the size claims (the count is checked before it can wrap). A slice of another size is sampled (nearest) to the first slice's size. |
| `sampleVolume(v, s, t, r, repeatS, repeatT, repeatR, linear)` | Trilinear or nearest sample, each axis repeating or clamped. A non-finite coordinate samples 0. |
| `volumeLookup(v, c, sampler, linear)` | Where the boundary modes of `ExtendedSamplerParams` make `sampleVolume` read: the coordinate, the repeat flags and the weight of `borderColor` in the result. |
| `texcoordSetCount(mesh)` | The mesh's 2D coordinate sets that have one coordinate per position. A glyph mesh's atlas coordinates are not a set. |
| `clampTextureChannels(material, sets)` | §18.4.3: every texture whose `channel` is past the last of `sets` coordinate sets uses the last one, in MultiTexture stages, cube faces, 3D slices and the back material. The C API reports channels after this clamp. |
| `texture3DBoxDefault(textures)` | True when Appearance.texture is a 3D texture or a MultiTexture whose first stage is one (`TextureRef::appearanceTexture`, channel 0): the only case §33.2.4's 3D default applies. |
| `texCoords3Of(mesh, boxDefault)` | `MeshData::texcoords3`; else with `boxDefault` the §33.2.4 default over the bounding box (S along x, T along y, R from front (+z) to back (-z), each in [0, 1]); else the 2D coordinates with r = 0. |
| `applyTexture3DMatrix(ref, c)` | (s, t, r) after `texture3DMatrix`, dividing by a non-unit w. |

Both bundled renderers sample 3D textures in the base-colour slot and as
MultiTexture stages: `cpu_raster` (`Texture::sample3D`, trilinear unless the
magnification filter is nearest) and the OpenGL PoC (a `GL_TEXTURE_3D` on
unit 20 sampled at the `aVolumeCoords` attribute, one 3D texture per material,
in contexts with at least 21 texture units).

Null/default rules:

- `appearance == nullptr` → Unlit white (debug fallback, not spec-compliant).
- Appearance present, `material == nullptr` → Unlit white + any `Appearance.texture` in the Emissive slot (§12.2.5 rule 4; the MAT-001 correction).
- `Material` → Phong. `PhysicalMaterial` → Physical. `UnlitMaterial` → Unlit.

Texture enrichment

```cpp
std::vector<TextureCoordinateBake>
planTextureCoordinateBake(const MeshData &mesh, MaterialDesc &material,
                          const X3DNode *appearance);
void bakeTextureCoordinates(MeshData &mesh,
                            const std::vector<TextureCoordinateBake> &plan);
ExtendedSamplerParams extendedSamplerOf(const std::shared_ptr<X3DNode> &texNode);
TexCoordGenDesc texCoordGenOf(const X3DNode *geom, bool *has, int channel = 0);
void resolveTextureRefs(std::vector<TextureRef> &refs, const TextureResolver &resolver);
void enrichTextureRefs(std::vector<TextureRef> &refs,
                       const X3DNode *geom,
                       const X3DNode *appearance = nullptr);
```

- `bakeTextureCoordinates()` bakes §18.4.10 UV transforms into
  surface `MeshData::texcoordSets` and keeps `texcoords` as the set-zero mirror.
  Glyph atlas coordinates follow the [Text mesh contract](extract-text.md#glyph-atlas-meshes).
- A single transform applies to every set; a list selects transforms by set
  index.
- Empty lists leave the mesh unchanged.
- Identity transforms preserve UV values.
- The application order follows §18.4.10's matrix `Tc' = −C·S·R·C·T·Tc` as
  written: translate, add `center`, rotate, scale, subtract `center`. The point
  rotation and scale leave in place is therefore `−center`, as in
  TextureTransform3D (§33.4.7).
- The clause's prose differs from its matrix in two places: it speaks of
  rotation and scale "about the centre point", and one sentence rotates after
  the scale. The matrix and the numbered list are followed.
- `makeTextureTransform3x3()` produces the equivalent 3×3 matrix for shader
  upload.

`resolveTextureRefs()` applies the MFString fallback order (first non-failed URL wins) and threads decoded pixels from the `TextureResolver` callback onto `TextureRef::resolvedPixels`. It recurses into `Source::Multi` stages and cube faces. `Source::Inline` (PixelTexture) and `Source::Movie` refs are skipped.

- `SceneExtractor` also accepts an optional `TextureResolverWithBase(url,
  baseUrl)` after the plain callback, followed by a fallback base string;
  `RuntimeSession` forwards `SessionOptions::textureResolverWithBase` and
  `baseUrl`.
- When set, the contextual callback takes precedence.
- Each ref keeps weak source-node identity and receives that node's
  `Scene::nodeBaseUrls` entry in `TextureRef::baseUrl`, or the fallback base
  when the node has none or it is not known.
- This covers MultiTexture stages, cube faces, shader texture fields,
  projectors, and the six `background()` panorama faces (a Background's
  `*Url` faces take the Background node's base).
- Movie refs also carry `baseUrl` for hosts that load them.
- Standalone callers pass the contextual callback as the fourth
  `resolveTextureRefs` argument and fill `TextureRef::baseUrl` themselves.
- The Ready memo keys on `(baseUrl, url)` for the contextual path and on the
  URL alone for the plain path.
- `TextureRef::refreshGeneration` counts the source node's
  [autoRefresh](system-asset-io.md#autorefresh) reloads. A new value retires
  that node's memo entries into the optional fifth `resolveTextureRefs`
  argument (`stale`), whose surface the ref keeps until the url answers Ready.
- Authored URLs and fallback order are unchanged.
- See [ADR-0063](../../explanation/decisions/0063-resolver-base-urls.md).
- `texCoordGenOf()` selects a `TextureCoordinateGenerator` from the requested
  geometry channel.
- `enrichTextureRefs()` resolves named `texCoordMapping` labels against
  `MultiTextureCoordinate` children and carries the generator and its matching
  transform on each `TextureRef`.
- Authored mesh UVs are transformed once during extraction; generated UVs
  receive `generatedTransform` after generation in the consumer.
- A single TextureTransform applies to all channels; named
  MultiTextureTransform mappings align with the corresponding coordinate
  mappings.
- When several MultiTexture stages share a coordinate set, extraction copies
  its untransformed coordinates for later stage transforms. Each stage uses
  the transform at that stage's position in MultiTextureTransform (§18.4.5).
- Live transform and nested coordinate edits are registered in the
  geometry/material dependency indices: baked UVs and generated-coordinate
  descriptors update through RenderDelta.
- RuntimeSession regressions exercise both event paths.
- The CPU reference host implements all eleven Table 18.6 modes for unlit,
  Phong and PBR: SPHERE, CAMERASPACENORMAL, CAMERASPACEPOSITION,
  CAMERASPACEREFLECTIONVECTOR, SPHERE-LOCAL, COORD, COORD-EYE, NOISE,
  NOISE-EYE, SPHERE-REFLECT and SPHERE-REFLECT-LOCAL.
- Local modes use interpolated pre-transform positions/normals.
- Noise uses deterministic three-dimensional Perlin noise with authored scale
  and translation; refraction uses the authored index ratio and eye position,
  with zero on total internal reflection.
- Those are explicit implementation choices for the underspecified
  noise/refraction prose.
- The OpenGL PoC evaluates all eleven modes per fragment
  (`examples/poc_renderer/shaders/texgen.glsl`, the same noise and refraction
  choices) and applies the generated-coordinate transform; `texgen_gl_test.py`
  covers the camera-space modes and the reflection vector,
  `texgen_local_gl_test.py` the local, noise and refraction modes.
- Like the CPU, it gives each texture slot and MultiTexture stage its own
  generator or UV set.

#### Cube-map environment textures (§34)

Every cube map is fixed to the world axes
([ADR-0108](../../explanation/decisions/0108-world-fixed-cube-maps.md)).

| Part | Behaviour |
|---|---|
| Lookup direction | `cubeLookupDirection(ref, authored, generated, eyeToWorld)` (`runtime/events/Texture3D.hpp`): the generator's (s, t, r) vector (eye-space modes carried to world by the inverse view rotation), else the authored TextureCoordinate3D/4D (`MeshData::texcoords3`) as it is, else the camera-space reflection vector carried to world; then `texture3DMatrix`. |
| `texture3DMatrix` | TextureTransform3D / TextureTransformMatrix3D, set for `Source::Tex3D` and `Source::Cube` refs and stages. |
| Faces | Figure 34.1 with the Background panorama convention (cpu_raster `cubeFaceUv`; GL `sampleCubeFaces` over a six-layer texture array). |
| ComposedCubeMapTexture | `Source::Cube` ref with six `cubeFaces`. |
| ImageCubeMapTexture | `Source::Cube` ref with a `url` and no `cubeFaces`; `resolveTextureRefs()` resolves it as one image, which the `TextureResolver` decodes to six layers (`TexturePixels::layers`, [ADR-0059](../../explanation/decisions/0059-cube-map-images-through-texture-decode.md); DDS through the bundled decode backends, see [Texture Decode Seam](system-texture-decode.md)). |
| GeneratedCubeMapTexture | `Source::Cube` ref carrying `generatedCube` (node, `update`, `size`). |
| `generatedCubeMaps()` | One `GeneratedCubeMapDesc` per sampled cube, EnvironmentLight cubes first, then by first user in [`placementOrder()`](extract-deltas.md#placement-identity). See the fields below. |
| `GeneratedCubeMapSystem` | Resets NEXT_FRAME_ONLY to NONE at the start of the following tick ([ADR-0060](../../explanation/decisions/0060-generated-cube-maps-local-frame.md)). |

| `GeneratedCubeMapDesc` field | Meaning |
|---|---|
| `worldOrigin` | The first EnvironmentLight's origin, else the local origin of the first user placement |
| `users` | Placements whose material, back material or shader fields sample the cube |
| `size`, `update` | The node's fields |
| `render` | `update` is not NONE |

The consumer draws six views along the world axes from `worldOrigin` without the users, and keeps the
faces while `update` is NONE.

A host can call `generatedCubeMaps()` every frame. It reads only the placements that sample a cube,
which the extractor records when it reads their materials, and the scene nodes on a path to an
EnvironmentLight. Between a hierarchy edit and the next `delta()` it searches the whole scene for
EnvironmentLights.

Both hosts sample a cube ref in any material slot and as a MultiTexture
stage. cpu_raster keeps generated faces in `GeneratedCubeCache`; the GL PoC
keeps a six-layer render target per node and binds up to four distinct cubes
per draw. `examples/LayerRender.hpp` `generatedCubePass` picks the layer whose
lights, background and fog the faces show.

#### RenderedTexture (§18.4.7, X3D 4.1)

A RenderedTexture is drawn by the consumer from a separate scene, its
`children` ([ADR-0086](../../explanation/decisions/0086-rendered-texture-scenes.md)).

| Part | Behaviour |
|---|---|
| Texture ref | `Source::Rendered` carrying `rendered` (node, `width`, `height`, `depthMap`). Sample the image last drawn for `rendered.node`; white before the first draw. |
| Scene | Items whose `RenderItem::renderedTexture` is the node, on paths starting at it (its frame is the origin). The main pass, `layers()`, `sceneWorldBounds()` and `lights()` leave them out. Lights, LocalFogs, projectors and ClipPlanes there apply only there. |
| Descriptor | `SceneExtractor::renderedTextures()`: one `RenderedTextureDesc` per RenderedTexture, nested ones first. Draw in list order. |
| Camera | The first X3DViewpointNode among the children (placed by its Transform ancestors), else the navigation layer's bound Viewpoint. Billboards and LODs in the scene face this camera. |
| Background, Fog, headlight | The first X3DBackgroundNode, Fog and NavigationInfo among the children. Without them: transparent black, no fog, headlight on. None of them binds. |
| Image | `width` x `height`; `colorDepth` 1..4 channels; `depthMap` stores depth instead of colour. `dimensions` (width, height, components) replaces the three once it differs from its default `128 128 4`. |
| Draws | `render` is this tick's decision from `RenderedTextureSystem`: never while `enabled` is FALSE; with `singleFrame` TRUE once (again after any field write other than `isActive`); otherwise every `updateInterval` seconds (0: every tick). `update` ALWAYS draws every `updateInterval` seconds, and at once when the node is enabled again. NEXT_FRAME_ONLY draws once and goes back to NONE, as an event, at the next tick. NONE leaves the schedule to the fields above. Nothing draws before the first tick. Without the System, an enabled texture draws every frame. |
| Output | `output.write` when the frame may be saved: `url` is not empty and fewer than `maxNumberFrames` (0: unlimited) files are in the series. `output.urls` are the url entries, numbered before the extension when `replaceImage` is FALSE (`shot.png` → `shot3.png`), relative to `output.baseUrl`. The host decides whether it may write files. |
| `isActive` | TRUE from the first saved frame until the series ends (singleFrame: after its file; otherwise at `maxNumberFrames`), `url` empties or the node is disabled. |

| Host | Drawing |
|---|---|
| cpu_raster | `RenderedTextureCache` (`RenderOptions::renderedTextures` keeps images across frames); depth as linear eye depth (0 near, 1 far); `colorDepth` 1 and 2 keep R as grey. Files are not written. |
| GL PoC | One colour and depth texture pair per node; `colorDepth` and `depthMap` select the channels by texture swizzle. Files are not written. |

#### Texture projectors (§42)

- `SceneExtractor::projectors()` returns one world-resolved `ProjectorDesc`
  per active projector: colour, intensity, ambientIntensity, location,
  direction, up vector, view and projection matrices, near/far and parallel
  extents scaled by the local frame, `aspectRatio` from the resolved image,
  the texture as a resolved `TextureRef`, and `global`/`scopeRoot`.
  `projectorApplies(desc, item)` tests the scope; a projector reaches only
  items of its own layer.
- `ProjectorDesc::project(world, s, t)` returns the texture coordinates of a
  point inside the volume.
- Both hosts light the scene through a projector as an unattenuated light
  (positional for TextureProjector, directional for TextureProjectorParallel)
  filtered by the projected texel's rgb x alpha and zero outside the volume
  ([ADR-0061](../../explanation/decisions/0061-texture-projectors-as-lights.md)):
  cpu_raster through `EyeLight::projected`, the GL PoC through
  `shaders/projector.glsl` (up to three projectors on units 13-15).
- `shadows` and `shadowIntensity` shadow a projector's light as a light's:
  cpu_raster by a ray test, the GL PoC by one depth layer through the
  projector's projection.
- `TextureProjectorSystem` emits `aspectRatio` for a PixelTexture, and for an
  ImageTexture or MovieTexture from the `width`/`height` outputs the session
  reports once its url resolves.
- `extendedSamplerOf()` resolves the full §18.4.9 sampler state onto
  `TextureRef::extSampler`: boundary modes S/T/R (`REPEAT`, `CLAMP`,
  `CLAMP_TO_EDGE`, `CLAMP_TO_BOUNDARY`, `MIRRORED_REPEAT`),
  magnification/minification filters, `generateMipMaps`, anisotropy, and
  `borderColor`, plus three hints the SDK does not act on: `borderWidth`
  (clamped to 0..1), `texturePriority` (clamped to 0..1) and
  `textureCompression` (`TextureCompression`, default `Default`).
- When a `TextureProperties` node is present it governs and the texture node's
  `repeatS`/`repeatT` are ignored (§18.4.9); otherwise the boundary modes
  derive from `repeatS`/`repeatT` (`Repeat` / `ClampToEdge` per §18.2.3).
  The legacy `TextureRef::repeatS`/`repeatT` and `SamplerParams` follow the
  same rule: with a `TextureProperties` node they are TRUE for `REPEAT` and
  `MIRRORED_REPEAT`.
- The CPU reference sampler (`examples/cpu_raster/cpuraster/Texture.hpp`)
  consumes this state and implements REPEAT, CLAMP, CLAMP_TO_EDGE,
  CLAMP_TO_BOUNDARY (using the extracted border color, default `0,0,0,0`) and
  MIRRORED_REPEAT, plus magnification nearest-vs-bilinear.
- Each mode clamps to its own §18.4.9 Table 18.7 range: CLAMP to `[0,1]`,
  CLAMP_TO_EDGE to `[1/(2N), 1-1/(2N)]`, CLAMP_TO_BOUNDARY to `[-1/(2N),
  1+1/(2N)]`, and MIRRORED_REPEAT is mirrored then clamped as CLAMP_TO_EDGE.
- Under bilinear filtering CLAMP and CLAMP_TO_BOUNDARY let the outermost taps
  read the border color, so CLAMP differs from CLAMP_TO_EDGE near a texture
  edge.
- When `generateMipMaps` is true, the CPU builds box-filtered mip levels and
  consumes the minification filter using per-channel fragment derivatives.
- Nearest/bilinear and nearest/trilinear mip selection are supported.
- Without generated levels, mip filters fall back to their corresponding
  base-level filter.
- Anisotropy is clamped to the supported maximum of 16.

#### EnvironmentLight (X3D 4.1)

`SceneExtractor::environmentLights()` returns one world-resolved
`EnvironmentLightDesc` per active EnvironmentLight placement (`on` TRUE), with
both textures resolved through the TextureResolver like material cube maps.
`examples/LayerRender.hpp` splits them per layer (`LayerPass::environmentLights`)
and gives a RenderedTexture's lights to its own pass. Each call walks
only the paths to an EnvironmentLight, as `lights()` and `projectors()` do for
their nodes ([light walk](extract.md)).

| Field / function | Meaning |
|---|---|
| `color`, `intensity`, `ambientIntensity`, `shadows`, `shadowIntensity` | As authored. |
| `diffuseCoefficients` | 27 floats: nine RGB spherical-harmonic coefficients, coefficient-major, real SH basis order (l = 0; l = 1, m = -1..1; l = 2, m = -2..2), the glTF `EXT_lights_image_based` layout. They are as authored and evaluate to irradiance: a uniform radiance of 1 is π / 0.282095 in the first triple. Another count is ignored. |
| `diffuseTexture`, `specularTexture` | `TextureRef` (`Source::Cube`); a GeneratedCubeMapTexture carries `generatedCube` and is drawn by the renderer from `worldOrigin` along the world axes. |
| `worldOrigin` | The `origin` field, world-resolved. |
| `environmentToWorld` | The light's world rotation times its `rotation` field (orthonormal). |
| `global`, `scopeRoot`, `scopePath`, `renderedScene` | Scope: `environmentLightApplies(desc, item)` is TRUE for a global light in the item's layer or RenderedTexture scene, or for items under the light's enclosing grouping placement. |
| `environmentDirection(desc, worldDir, texture)` | A world direction in the frame of `texture`: the world axes for a generated cube, else the environment frame. |
| `irradianceDirection(desc, worldDir)` | The frame of the irradiance coefficients: the environment frame for authored ones, else that of `diffuseTexture`. |
| `irradianceCoefficients(desc)` | Coefficients of irradiance / π: `diffuseCoefficients` divided by π, or those projected from `diffuseTexture`'s six faces (`projectIrradiance`, solid-angle weighted at 16 or more points along each side of a face, sRGB-decoded, cosine-lobe convolved); nullopt while a face is pending. |
| `evalIrradiance(c, dir)` | Irradiance / pi in an environment-frame direction, clamped at zero. |

Both example hosts shade with them (formulas in
[Shaders](shaders.md#ibl-environmentlight)): diffuse from the coefficients,
specular from the specular cube's base level along the reflection vector.
A generated diffuse cube is projected after it is drawn (the GL PoC reads it
back). Neither host casts EnvironmentLight shadows.

#### MultiTexture stage combining (§18.4.3)

- `appendSlot()` in `MaterialSystem.cpp` retains stage controls and channel identity.
- The CPU combines every Table 18.3 mode, including BLEND*, DOTPRODUCT3 and
  MODULATEALPHA/MODULATEINV operations, with separate RGB/alpha mode tokens.
- `source` replaces Arg2 with DIFFUSE, SPECULAR or FACTOR, and `function`
  transforms the operation result.
- Each stage and each ordinary material texture slot samples its own
  mapped/generated coordinates and derivatives.
- Unlit Appearance textures are consumed through the Emissive slot.
- The OpenGL PoC runs the same combiner in GLSL
  (`examples/poc_renderer/shaders/multitexture.glsl`) for up to eight stages
  over UV sets 0-7, with a coordinate mapping (UV set or generator) per stage
  and per material slot in `shaders/texgen.glsl`.
- It drops to four stages when the context has fewer than 23 fragment texture
  image units, and binds up to four cube maps per draw (one with fewer than 26
  units).
- `multitexture_gl_test.py` covers it.

Table 18.3's entries for REPLACE and SELECTARG2 can be read two ways. The CPU takes REPLACE as the stage texture (Arg1) and SELECTARG2 as the previous result (Arg2), following their described operation meanings. The reference-host tests use hand-computed expected values for these choices.

Lights

```cpp
// class LightSystem
std::vector<LightDesc> collect(const Scene &scene);
```

Returns all active (`on == true`) lights. The CPU consumes eight authored lights in addition to the optional headlight, and applies per-light triangle occlusion when `shadows` is true; `castShadow`, visibility and `shadowIntensity` affect that query. World direction and location are resolved into the returned `LightDesc` fields. For DirectionalLight and SpotLight, a nonzero transformed direction yields a unit `worldDirection` even when the authored vector is very short or long. The `global` flag and `scopeRoot` pointer are carried verbatim from the authored node — not promoted or interpreted. `node` and `path` name the light node and its ancestors for that placement (the glTF exporter uses them to keep a light under an animated Transform).

Asset resolver (bytes seam)

```cpp
// Type alias
using AssetResolver = std::function<AssetResult(const std::string &url, AssetKind kind)>;
```

One type, two invocation contracts (documented in `AssetResolver.hpp`):

- Contract A (render-time, texture/movie): `Status::Pending` is legal; consumer retries next frame.
- Contract B (parse-time, Inline/EXTERNPROTO): must return `Ready` or `Failed` synchronously; `Pending` is incoherent.

Texture resolver (decoded-pixel seam)

```cpp
using TextureResolver = std::function<TexturePixelResult(const std::string& url)>;
TextureResolver makeNullTextureResolver(); // always returns makeFailed()
```

RGBA8 pixels, bottom-left origin (GL convention). `SceneExtractor` calls
`resolveTextureRefs()` during extraction; standalone consumers can call it directly.

`TextureRef::Source::Buffer` remains reserved for existing consumer switches.
It has no payload fields or extraction path. All source enumerator values stay
unchanged. Decoded image data crosses the `TextureResolver` seam as
`TexturePixelResult`.

The extracted volume texture identifies the selected 3D source or 2D fallback.
It preserves coordinate mappings, per-stage transforms and packed texels.
Consumers can distinguish pending, disabled and incompatible sources.

### Movies

The host opens and decodes movies. `SceneExtractor::movies()` lists every
MovieTexture in the scene as a `MovieDesc`, drawn or not: its urls and base, the
refresh generation, and the time in the movie to show. The host reports what it
opened (`reportTextureLoaded`, `reportMovieDuration`, `reportMovieHasSound`) and gives the
sound to [`SoundSystem::setMovieTrack`](sound.md). C hosts use
[`x3d_movie`](../c-api/render-feed.md#movies).

| pl_mpeg entry point | Use |
|---|---|
| `io::plmpeg::Movie::open(bytes)` | One movie from memory: size, frame rate, duration, `frame(seconds)` and `sound()`. A jump decodes from the nearest intra picture. |
| `io::plmpeg::makePlMpegMovieDecoder(resolver)` | A `MovieDecoder` that keeps a `Movie` for each url |

Both read MPEG-1 program streams and elementary video streams when
`X3D_CPP_BUILD_PLMPEG` is enabled.

`MovieDecoder` is a consumer-owned callback. The OpenGL example reads the
source-media position from `MediaTimeSystem::movieFrameTime(movie)`, then calls
`decodeMovieCandidates` with the authored URLs and a decoder bound to the
texture's document base. The decoder returns a frame and, when available, the
normal duration in seconds. Candidate resolution uses the texture source base
and identifies the selected URL so the renderer can reuse its cached frame
while that candidate is pending. The consumer passes a newly discovered duration to
`reportMovieDuration` and uploads the frame. The shared media clock handles
forward and reverse playback, looping, pauses, and the frozen frame after a stop.

### Texture load outputs (X3D 4.1)

X3D 4.1 adds outputOnly fields that describe a loaded texture
(`runtime/extract/TextureOutputs.hpp`). They are sent once a load succeeds,
never before a load or after a failure, and an unchanged value is not re-sent.
They do not dirty the texture, so they republish no material.

| Node | Outputs | Who reports them |
|---|---|---|
| `ImageTexture` | `width`, `height`, `colorDepth` | `RuntimeSession`, after each `fullSnapshot()`/`delta()`, from the surfaces the extractor resolved (`SceneExtractor::takeTextureLoads()` + `reportTextureLoads()`); delivered on the next tick. A host that drives `SceneExtractor` directly makes the same two calls. |
| `MovieTexture` | `width`, `height`, `colorDepth` | The host, from its decoded frames: `reportTextureLoaded(ctx, movie, {w, h, depth})`, or from C `x3d_session_set_movie` or `x3d_session_report_movie` |
| `MovieTexture` | `hasSound` | The host, with `reportMovieHasSound`, or from C as above |
| `ImageTexture3D` | `width`, `height`, `depth`, `colorDepth` | `RuntimeSession`, as for `ImageTexture`; `depth` is `TexturePixels::depth`. |

`SceneExtractor::probeTextureDecode(texture, url)` decodes one url of an
ImageTexture, ImageCubeMapTexture or ImageTexture3D through the same resolver
and memo, and returns nullopt when the extractor has no resolver. `RuntimeSession`
gives it to LoadSensor, so a watched texture loads when it decodes
([LoadSensor](system-loadsensor.md)).

`colorDepth` is the number of colour channels, 1 to 4 (§18.2.1). The decoder
sets `TexturePixels::components` when it knows the file's channel count (the
stb seam does, from the file's channels);
otherwise `colorDepthOf` infers it from the RGBA8 pixels (grey when R = G = B
everywhere, alpha when any A is below 255).

### Seam points

- `TextureResolver` seam — the consumer supplies a `TextureResolver` (for example the [stb, Wuffs or KTX2 decoder](system-texture-decode.md)) and calls `resolveTextureRefs()` after `materialOf()`; the SDK provides the stub `makeNullTextureResolver()` (always-failed, white-fallback rendering).
- `AssetResolver` seam — one callback for both render-time URL bytes and parse-time Inline/EXTERNPROTO bytes. `AssetKind` lets one resolver branch by intent and pick the appropriate async/sync policy.
- The extractors read fields by name with `geombounds::getField`, `geombounds::getNode` and `geombounds::hasField`. They use generated types to identify `MultiTexture` and `MultiTextureCoordinate` nodes.
- `runtime/extract/SceneExtractor.cpp` builds materials with `materialOf()`, enriches and resolves their texture references, and bakes texture coordinates for each distinct mesh variant. It calls `LightSystem::collect()` on snapshots with lights. `runtime/extract/SceneExtractorDelta.cpp` and `runtime/extract/SceneExtractorScopedUpdates.cpp` call it when a delta requires a light refresh.
- `runtime/extract/scene_extractor/SceneTextures.hpp` owns the extractor's resolvers and decoded surfaces, and `runtime/extract/scene_extractor/MeshCache.hpp` its meshes with baked texture coordinates. `runtime/extract/RenderPlacement.hpp` declares `lightApplies()`, `environmentLightApplies()` and `projectorApplies()` for testing placement scope.

## Related

- [ADR-0015: Extraction Pull Per Path](../../explanation/decisions/0015-extraction-pull-per-path.md)
- [Architecture](../../explanation/architecture.md)
- [Extraction pipeline](extract.md)
- [Ext firewall](ext-firewall.md)
