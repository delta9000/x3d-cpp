---
title: Members of the drawing data
summary: The members of the mesh, material, texture, light, camera and background values that a C++ renderer reads.
tags: [subsystem, extract, render-item, mesh, texture, light, camera]
updated: 2026-12-29
related:
  - extract.md
  - extract-textures.md
  - materials.md
  - ../c-api/render-feed.md
---

# Members of the drawing data

The values that an `sdk::RenderItem` and the [extractor calls](extract.md#extractor-calls) hand to a
renderer. All are plain structs in `x3d::sdk`, from `x3d/extract.hpp`. Vectors and colours have the members
`x`, `y`, `z`, `w` and `r`, `g`, `b`, `a`; `sdk::Mat4` has 16 column-major floats in `m`.
[Shading an item](../c-api/render-feed.md#shading-an-item) gives the lighting equations; the
C structs carry the same numbers.

## MeshData

`*item.mesh`, or `extractor.deformedMesh(id)` for an item with an H-Anim skin (`item.skin`) in its pose. Every per-vertex list is either empty or as long as `positions`.

| Member | Type | Meaning |
|---|---|---|
| `positions` | `std::vector<SFVec3f>` | In the item's own coordinates: apply `item.worldTransform` |
| `indices` | `std::vector<std::uint32_t>` | Three for a triangle, two for a line segment, one for a point. Always filled |
| `topology` | `sdk::Topology` | `Triangles`, `Lines` or `Points` |
| `normals`, `hasNormals` | `std::vector<SFVec3f>`, `bool` | Lines and points without them are not lit |
| `texcoords` | `std::vector<SFVec2f>` | The first coordinate set, with its TextureTransform applied, or places in the glyph atlas for a glyph mesh |
| `texcoordSets` | `std::vector<std::vector<SFVec2f>>` | The sets that `TextureRef::channel` numbers. Empty: `texcoords` is the only one |
| `colors`, `hasColors`, `colorsHaveAlpha` | `std::vector<SFColorRGBA>`, `bool`, `bool` | They replace the diffuse or base colour. Their alpha counts only with `colorsHaveAlpha` |
| `tangents`, `hasTangents` | `std::vector<SFVec4f>`, `bool` | Authored tangents, with the sign of the bitangent in `w` |
| `fogDepths` | `std::vector<float>` | The share of the fog's colour, in place of the one by distance |
| `ccw` | `bool` | Front faces wind counterclockwise |
| `solid` | `bool` | Hide back faces |
| `isGlyphMesh`, `atlas`, `atlasRevision` | `bool`, `std::optional<GlyphAtlasId>`, `std::uint64_t` | [Text](extract-text.md) quads and the host's atlas they read |
| `texcoords3`, `texcoordSets3`, `texcoordWeights`, `texcoordSetWeights` | Lists | [3D and 4D coordinates](extract-textures.md#exposed-interface) |
| `vertexAttributes` | List of `name`, `components`, `values` | Inputs of an [author shader](shaders.md) |
| `splats` | `std::optional<sdk::SplatData>` | [Gaussian splats](extract-splats.md) |
| `latticeIndex`, `sourceCoordIndex`, `sourceNormalIndex` | `std::vector<std::uint32_t>` | The grid place, Coordinate and Normal that a vertex comes from, where the geometry has them |
| `droppedForSize` | `bool` | Nothing was built, because the mesh is over `MeshBuildOptions::maxMeshVertices` |

## MaterialDesc

`item.material`. The [materials](materials.md) page has the rules.

| Member | Type | Meaning |
|---|---|---|
| `model` | `sdk::MaterialModel` | `Phong`, `Physical` or `Unlit` |
| `phong` | `sdk::PhongParams` | `diffuse`, `specular`, `ambientIntensity`, `shininess`, `occlusionStrength`. For `Phong` |
| `physical` | `sdk::PhysicalParams` | `baseColor`, `metallic`, `roughness`, `occlusionStrength`. For `Physical` |
| `emissive` | `SFColor` | Of every model, and the whole colour of `Unlit` |
| `transparency`, `normalScale` | `float` | Alpha is `1 - transparency` |
| `alphaMode`, `alphaCutoff` | `sdk::AlphaMode`, `float` | `Opaque`, `Mask`, `Blend` or `Auto`. `blended(mesh.colorsHaveAlpha)` says whether to blend |
| `doubleSided`, `backMaterial` | `bool`, `std::unique_ptr<MaterialDesc>` | A TwoSidedMaterial or a back material, and that material or null. Whether back faces show is `MeshData::solid` |
| `textures` | `std::vector<TextureRef>` | See the next section |
| `line`, `point`, `fill` | `sdk::LinePropertiesDesc`, `sdk::PointPropertiesDesc`, `sdk::FillPropertiesDesc` | Widths, point sizes and hatching |
| `acoustic` | `std::optional<sdk::AcousticDesc>` | AcousticProperties, for a sound engine of the host |
| `backMaterialConstraintMet` | `bool` | False where the two sides are not the same kind of material with the same textures, as §12.4.2 asks |

## TextureRef

| Member | Type | Meaning |
|---|---|---|
| `slot` | `TextureRef::Slot` | `BaseColor`, `Normal`, `Emissive`, `Occlusion`, `MetallicRoughness`, `Specular`, `Diffuse`, `Shininess` or `Ambient`. `Appearance.texture` is in `BaseColor` beside a material of any model, and in `Emissive` without one |
| `source` | `TextureRef::Source` | Where the pixels are: the table below |
| `url`, `baseUrl` | `MFString`, `std::string` | The files in order of preference, and the directory they start from |
| `resolvedPixels` | `sdk::TexturePixelResult` | What the host's texture resolver gave: `ready()`, `pending()` or `failed()`, and `pixels`, an `sdk::TexturePixelsRef`. Read again when a delta lists the item in `updatedMaterial` |
| `inlinePixels` | `SFImage` | `width`, `height`, `numComponents` and `data` of a PixelTexture. `data` has one byte for each component, not one packed value for each pixel, in rows from the bottom up |
| `channel` | `int` | The coordinate set to sample |
| `extSampler` | `sdk::ExtendedSamplerParams` | Boundary modes, filters and mipmaps: below |
| `multiStage`, `multiMode`, `multiSource`, `multiFunction`, `multiColor`, `multiAlpha` | | How a MultiTexture combines this stage. Refs of one slot are its stages in order |
| `hasTexCoordGen`, `texCoordGen`, `generatedTransform` | | Coordinates that the renderer works out itself (§18.4.8) |
| `cubeFaces`, `tex3d`, `tex3dSlices`, `texture3DMatrix` | | Cube maps and [3D textures](extract-textures.md#exposed-interface) |
| `generatedCube`, `rendered` | | The key of an image that the renderer draws itself |
| `multiStages` | `std::vector<TextureRef>` | The stages of a `Multi` source |
| `appearanceTexture`, `texCoordMapping` | `bool`, `std::string` | From `Appearance.texture`, and the authored name of the coordinate set (`channel` is its number) |
| `refreshGeneration`, `refresh`, `refreshPending` | `std::uint64_t`, `std::uint64_t`, `bool` | [autoRefresh](system-asset-io.md#autorefresh). A host that decodes `url` itself loads it again when `refreshGeneration` changes. `refreshPending`: the pixels are still the old ones |
| `resolvedUrl`, `sourceNode` | `std::string`, `std::weak_ptr<X3DNode>` | Which url the pixels came from, and the texture node |
| `repeatS`, `repeatT`, `repeatR`, `sampler` | | The authored wrap flags. `extSampler` has them and more |

| `source` | Pixels |
|---|---|
| `Url` | `resolvedPixels`, once ready |
| `Inline` | `inlinePixels` |
| `Movie` | The host decodes `url`: [movies](extract-textures.md#movies) |
| `Cube` | Six `cubeFaces`, or `resolvedPixels` with `layers` 6, or the cube that `generatedCube` names |
| `Tex3D` | `sdk::TexturePixels::depth` slices, `tex3d.texels` or `tex3dSlices` |
| `Rendered` | The image of the RenderedTexture that `rendered.node` names |
| `Multi` | `multiStages`, on a Background face. A material has its stages as separate refs |
| `Buffer` | Never produced |

`sdk::TexturePixels`: `width`, `height`, `rgba` (RGBA8, rows from the bottom up), `layers`, `depth`,
`components` of the source image and `allOpaque()`. `TexturePixelsRef` is a shared pointer to a constant one.

| `sdk::ExtendedSamplerParams` member | Type |
|---|---|
| `boundaryModeS`, `boundaryModeT`, `boundaryModeR` | `sdk::BoundaryMode`: `Repeat`, `Clamp`, `ClampToEdge`, `ClampToBoundary` or `MirroredRepeat`. They already follow `repeatS`, `repeatT` and `repeatR` |
| `borderColor` | `SFColorRGBA` |
| `magnificationFilter` | `sdk::MagFilter`: `Default`, `AvgPixel`, `NearestPixel`, `Fastest` or `Nicest` |
| `minificationFilter` | `sdk::MinFilter`: the same, and `AvgPixelAvgMipmap`, `AvgPixelNearestMipmap`, `NearestPixelAvgMipmap`, `NearestPixelNearestMipmap` |
| `generateMipmaps`, `anisotropicDegree` | `bool`, `float` |
| `borderWidth`, `texturePriority`, `textureCompression` | `int`, `float`, `sdk::TextureCompression`: hints of TextureProperties |

## LightDesc

An entry of `extractor.snapshotLights()`. `lightsOf(id)` lists the ones that reach an item. Add the headlight
yourself where `headlight()` is true: directional, along the camera's view, white, `intensity` 1.

| Member | Type | Meaning |
|---|---|---|
| `type` | `LightDesc::Type` | `Directional`, `Point` or `Spot` |
| `color`, `intensity`, `ambientIntensity` | `SFColor`, `float`, `float` | |
| `worldDirection` | `SFVec3f` | Unit vector that the light shines along, for `Directional` and `Spot` |
| `worldLocation` | `SFVec3f` | For `Point` and `Spot` |
| `attenuation`, `radius`, `beamWidth`, `cutOffAngle`, `worldToFalloff` | | `sdk::lightFalloff(light, point)` computes the factor from them |
| `shadows`, `shadowIntensity` | `bool`, `float` | |
| `global`, `scopePath` | `bool`, `sdk::PathKey` | Which items it reaches; `lightsOf` has applied them |
| `scopeRoot` | `const X3DNode *` | The group whose items a light that is not global reaches |
| `node`, `path` | | The light node and its ancestors |

## CameraDesc

`extractor.camera()`, or `camera` of an entry of `layers()`.

| Member | Type | Meaning |
|---|---|---|
| `viewMatrix` | `sdk::Mat4` | World to eye. The eye looks along -Z |
| `fieldOfView` | `float` | Radians across the shorter side of the viewport |
| `nearPlane`, `farPlane`, `farLimited` | `float`, `float`, `bool` | `farPlane` clips only where `farLimited`; else the content may lie past it |
| `ortho`, `orthoFieldOfView` | `bool`, `std::vector<float>` | An OrthoViewpoint; `orthoBounds()` gives its left, bottom, right and top |
| `cameraChanged` | `bool` | Differs from the last one handed out |
| `projection` | `std::optional<sdk::HostProjection>` | The host's own projection, on the camera of a view it registered with `setViewVolumes`. Draw that view with your own matrix |

`sdk::projection(camera, aspect)` and `sdk::reverseProjection(camera, aspect)` make the matrix from these. They do not read
`projection`.

## BackgroundDesc

`extractor.background()`, or `background` of an entry of `layers()`. `node` is null when none is bound.

| Member | Type | Meaning |
|---|---|---|
| `skyColor`, `skyAngle` | `std::vector<SFColor>`, `std::vector<float>` | From straight up to straight down, with an angle for each colour but the first. The lengths are as authored, so either list can be too short |
| `groundColor`, `groundAngle` | The same | From straight down up |
| `front`, `back`, `left`, `right`, `top`, `bottom` | `sdk::TextureRef` | The panorama. `hasPanorama()` says whether there is one |
| `transparency` | `float` | Of the gradient |
| `orientation` | `sdk::Mat4` | Its rotation in the world |
| `revision` | `std::uint64_t` | Differs when anything above does |
| `backgroundChanged` | `bool` | `revision` differs from the last one handed out |

## FogDesc

`extractor.fog()`, or `fog` of an entry of `layers()`. The entries of `snapshotLocalFogs()` are
`sdk::LocalFogDesc`, with the first four members and the grouping node they hold for, `scopeRoot` and
`scopePath`.

| Member | Type | Meaning |
|---|---|---|
| `color` | `SFColor` | |
| `fogType` | `FogDesc::Type` | `Linear` or `Exponential` |
| `visibilityRange` | `float` | 0 is no fog |
| `worldToFogDistance` | `sdk::Mat4` | Maps a world offset from the eye to the units of the range |
| `fogChanged` | `bool` | Differs from the last one handed out |

## ClipPlaneDesc

An entry of `item.clipPlanes`, at most six.

| Member | Type | Meaning |
|---|---|---|
| `planeWorld` | `SFVec4f` | `a`, `b`, `c`, `d` in `x`, `y`, `z`, `w`. A world point shows where `a x + b y + c z + d` is not negative |
| `node` | `const X3DNode *` | The ClipPlane |
