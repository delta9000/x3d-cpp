---
title: Mesh import
summary: How glTF, BVH, Gaussian splats and, with optional backends, OBJ, FBX, Collada and USD become X3D documents, from code or with `x3d import`.
tags: [subsystem, import, gltf, bvh, usd, assimp, texture-pipeline, cli]
updated: 2027-01-01
related:
  - ../../explanation/decisions/0078-mesh-import-in-the-sdk.md
  - ../../explanation/decisions/0044-asset-import-backend-selection.md
  - ../../explanation/decisions/0043-usd-material-portable-glsl-seam.md
  - 3d-tiles.md
  - gltf-export.md
  - cli-suite.md
---

# Mesh import

`runtime/import/` is the SDK's mesh importer. A backend reads a model file into
an `ImportScene`, the intermediate representation in `ImportScene.hpp` that
holds values and indices and no third-party types. `planTextures()` writes the
scene's images, and `emitDocument()` builds an X3D document from it.
`importFile()` runs all three. The library is `x3d_cpp::import`. It links the
authoring runtime and no parser, execution context or extractor. `x3d/sdk.hpp`
re-exports it as `sdk::importer`, `sdk::importFile`, `sdk::ImportOptions` and
`sdk::ImportResult`. The decision is
[ADR-0078](../../explanation/decisions/0078-mesh-import-in-the-sdk.md).

`x3d import` is the command-line front end (see [CLI](#cli)). Together with
`x3d extract -o model.glb` ([glTF export](gltf-export.md)) it gives glTF round
trips in both directions.

## Backends

| Backend | Formats | Library | Build option | Priority |
|---|---|---|---|---|
| `gltf` (cgltf) | `.gltf`, `.glb` | `x3d_cpp::import` | always built | 100 |
| `bvh` | `.bvh` | `x3d_cpp::import` | always built | 100 |
| `splats` | `.spz`, and `.ply` whose header declares [Gaussian splats](extract-splats.md#capture-files) | `x3d_cpp::import` | always built | 100; 110 for `.ply` |
| `assimp` | every extension the system Assimp lists (OBJ, FBX, Collada, PLY, STL, 3DS, ...) except X3D, VRML and `.xml`, which belong to the parser (`x3d convert`) | `x3d_import_assimp` (source tree) | `X3D_CPP_BUILD_ASSIMP` (needs a system Assimp) | 50; 10 for glTF |
| `usd` (tinyusdz) | `.usd`, `.usda`, `.usdc`, `.usdz` | `x3d_import_usd` (source tree) | `X3D_CPP_BUILD_USD` (fetches tinyusdz, applies `runtime/import/usd/tinyusdz.patch`) | 100 |

`builtinBackends()` returns a registry with `gltf`, `bvh` and `splats`. `addAssimpBackend()` and
`addUsdBackend()` add the others. `BackendRegistry::select` picks the highest
positive priority (the first registered wins ties), and `ImportOptions::backend`
or `--backend` picks one by name. The Assimp and USD backends are optional
source-tree libraries because they carry third-party dependencies.

The USD backend composes and types the stage itself; tinyusdz reads the layers
and Tydra converts meshes, materials and skeletons.

| Step | Source |
|---|---|
| Opens layers, USDZ members and textures inside the model's directory | `UsdFiles.cpp` |
| Composes sublayers, inherits, variants, references, payloads and specializes in USD's strength order, with layer offsets, list edits of relationship targets and instances | `UsdCompose.cpp` |
| Builds the typed stage: tessellates implicit shapes (32 sides), converts double and half arrays, reads points and curves, drops what USD does not draw (`over` without `def`, `class`, purpose `guide` and `proxy`). A prim that cannot be read stays as a group | `UsdStage.cpp` |
| Converts the Tydra scene to the `ImportScene` | `UsdSource.cpp` |

The tinyusdz patch reads the full UsdLuxLightAPI inputs (colour, intensity,
exposure, ...) on every light type and USDA syntax and value types that
tinyusdz refused, triangulates polygons of any size, reads doubles from
`.usdc` files correctly in optimized builds, and keeps one bad mesh or material
from failing a file. It also bounds the reader on malformed files and opens a
model's path as written, without expanding shell variables in it.

The glTF, Assimp and USD backends open only the model and regular files in its
directory tree (in the document's tree when a scene inlines the model):
buffers, material libraries, layers and USD textures elsewhere are treated as missing
([ADR-0038](../../explanation/decisions/0038-local-resolver-path-confinement.md)).
A USD asset whose references go up to a sibling directory therefore loads
without them, with a warning for each. Import a root layer placed above both.

Assimp's own readers are not safe on hostile files: some damaged MDL, COB, LWO
and PLY files crash or stall version 5.3.1 before this backend sees their
content. Read untrusted files of these formats in a separate process.

A file can name one accessor, image or mesh any number of times, so an import
also fails past these limits:

| Limit | Value |
|---|---|
| glTF nodes above a node, nested JSON values | 1000 |
| glTF data after each use of an accessor, image or name is copied | 512 MiB, or 8 times the loaded buffers when that is larger |
| Document data emitted from any backend (skinned copies, baked morph keys, interpolators) | 1 GiB, plus twice the meshes and 32 times the animation values of the model |

A USD file fails to load past these limits:

| USD limit | Value |
|---|---|
| Nested prims, components in a joint path | 256 |
| Nested dictionaries | 64 |
| Assets nested through sublayers | 32 |
| Memory for the values of one `.usdc` layer | 1 GiB |
| Prims of the composed stage | about 1 GiB of prims, properties, animation keys, relationship targets, text and metadata; each prim counts at least 8 KiB, each file opened 64 KiB. Equal instances count once, and an animated array outside a SkelAnimation counts one sample. Loading peaks at two to three times this size |
| Composition arcs and target parents followed at once | 400 |
| Bytes read from other files | 1 GiB for layers, 1 GiB for textures; a file past the limit is treated as missing |

## What each backend reads

BVH carries a skeleton and a motion clip, and a splat capture one
GaussianSplats node. The other backends carry meshes and
the scene content listed below.

| Content | glTF | Assimp | USD |
|---|---|---|---|
| Hierarchy | all scene roots; TRS or matrix; `EXT_mesh_gpu_instancing`; `KHR_node_visibility` | node tree; FBX pivots collapsed, FBX axes and unit applied to the root (one unit is `UnitScaleFactor` centimetres, 1 when the file has none or an unusable one) | every root prim; visibility, static and animated; `instanceable` prims and PointInstancer instances (each copies its prototype's nodes, up to 2²⁰ scene nodes; meshes are shared); Z-up and `metersPerUnit` wrapped in a `stage` root |
| Geometry | triangles, strips, fans, lines, points; positions, normals (flat facets when missing), `TEXCOORD_0` to `TEXCOORD_31` (a larger n, a material `texCoord` past it, or a set that is not VEC2 is reported and not read), `COLOR_0` (VEC3 or VEC4; another width is reported and not read); `KHR_gaussian_splatting` points, [SPZ-compressed](extract-splats.md#capture-files) ones included | triangulated faces, lines, points (vertices without faces are a point cloud); all UV sets; colour set 0; smooth normals generated when missing | triangulated meshes, flat facets when a polygonal mesh (`subdivisionScheme` `none`) has no normals; the control cage of a subdivision surface; Cube, Sphere, Cylinder, Cone, Capsule and Plane; Points and BasisCurves; every primvar UV set; `displayColor` and `displayOpacity`; GeomSubsets split by material; `orientation = "leftHanded"` rewound |
| Feature metadata | `EXT_mesh_features` attribute, implicit and texture IDs, `EXT_structural_metadata` property tables, per-vertex property attributes, property texture descriptors and legacy `_BATCHID` on X3D Shapes. See [3D Tiles](3d-tiles.md#metadata-and-feature-picking). | — | — |
| Materials | metallic-roughness, unlit, `KHR_materials_*` (emissive_strength, ior, clearcoat, transmission factor, volume of a transmissive material, pbrSpecularGlossiness); white, fully metallic and rough when a primitive names none | Phong, PBR and unlit, glTF alpha mode | UsdPreviewSurface (both workflows, ior, clearcoat, opacityThreshold); `displayColor` materials |
| Textures | external, GLB buffer view, base64 data URI (standard or URL-safe alphabet; malformed data is reported and the image dropped); samplers; `KHR_texture_transform` baked into UVs | external and embedded (compressed or raw BGRA); separate roughness, metallic and opacity images [packed](#textures). A path is found by its longest suffix that exists below the model's directory, letter case aside, so `C:\work\Tex\Wood.png` finds `tex/wood.png` | external and USDZ-packed; wrap modes; any output channel, scale and bias of roughness, metallic, occlusion and opacity [packed](#textures); scale of colour textures as the material's colour; a texture without coordinates colours the surface with its texel at (0, 0); UsdTransform2d baked into UVs |
| Cameras | perspective, orthographic | perspective, orthographic | GeomCamera, perspective and orthographic |
| Lights | `KHR_lights_punctual` | directional, point, spot; area as point | Distant; Sphere (spot with ShapingAPI cone); Rect and Disk as hemispherical spots; Cylinder as point; Dome without an image as a uniform environment |
| Environment | [X3D environment extras](gltf-export.md#environment-extras), in a [format](gltf-export.md#extras-format) the importer knows, for Background, TextureBackground and Fog, including LocalFog scope | — | — |
| Skins | skins with inverse bind matrices and [HAnim identity extras](gltf-export.md#hanim-identity) | bones (one skin per node over its bones) | UsdSkel skeletons, joint influences, `geomBindTransform` |
| Morph targets | position and normal targets, default weights | anim meshes (stored as deltas) | BlendShapes |
| Animation | TRS, weights, `KHR_animation_pointer` (material, light, camera and visibility fields); STEP, LINEAR, CUBICSPLINE | TRS keys (Assimp gives no per-key interpolation), morph channels | Xform time samples, with keys added every 15° where a rotation op turns further than that between two samples (at most 65,536 added keys a model); SkelAnimation joints and blend-shape weights |

glTF reads `EXT_meshopt_compression` and `KHR_meshopt_compression` in
`ATTRIBUTES`, `TRIANGLES`, and `INDICES` modes, with `NONE`,
`OCTAHEDRAL`, `QUATERNION`, and `EXPONENTIAL` filters. The KHR extension
also supports `COLOR`. The importer uses decoded buffer views for both
required and optional compression, with a cumulative 512 MiB decoded size
limit. For glTF models carrying feature metadata, the default aggregate declared buffer limit is 256 MiB. Structural tables use an inline schema, a schema data URI or a schema file confined to the model directory.

With `X3D_CPP_BUILD_DRACO=ON` (in the `full` preset), glTF also reads
`KHR_draco_mesh_compression` through the Google Draco 1.5.9 decoder: triangle
and point primitives with positions, normals, texture coordinates, colours,
joints, weights and other generic attributes. The importer checks the Draco
header, attribute counts, point and face counts against the same 512 MiB
decoded budget before the decoder allocates, and reports a malformed or
truncated payload as an import error. The bundled cgltf is patched
(`runtime/import/gltf/vendor/cgltf-draco-ids.patch`) so the extension's
attribute map keeps Draco attribute IDs, which need not be valid accessor
indices. With the option OFF, a Draco-compressed mesh is an import error that
names the extension.

With `X3D_CPP_BUILD_KTX2=ON`, glTF import selects the image identified by
`KHR_texture_basisu` for external files, data URIs and GLB buffer views. With
the option off, an optional extension uses the core PNG or JPEG source when
present. A required `KHR_texture_basisu` makes the import fail in that build.
See [KTX2 decoding](system-texture-decode.md#ktx2-images).

A texture with `EXT_texture_webp` keeps its PNG or JPEG source when it has one, since those are the
formats every X3D browser reads, and else takes the WebP image. The image is written as it
is: the C++ decoders here do not read WebP, while web browsers and the [native
host](../examples/wgpu-host.md) do. The report lists it as approximated.

### What is refused or left out

Each backend reports what it does not read in `ImportReport::warnings`. An
`ImportWarning` has the text (`message`), what it concerns (`content`, named by
`contentName`), whether that was dropped or approximated (`effect`), and how many
times it happened (`count`). `ImportReport::allWarnings()` adds the emitter's and
the textures' warnings.

glTF refuses these files. All but the first check run before cgltf validates the file.

| Refused | Detail |
|---|---|
| A required extension that is not listed above | As the glTF specification asks. A required `KHR_materials_*` extension changes only the look of a surface, so the file imports with a warning |
| A buffer view that runs past its buffer | |
| A misaligned accessor | Its offsets or view stride are not multiples of its component size (§3.6.2.4) |
| An unaligned GLB chunk | |
| An oversized accessor without a buffer view (zeros plus sparse values) | Its components exceed the file's buffer bytes (or decoded splats) or 64 Ki, whichever is larger |

| Backend | Warns about | Reads as |
|---|---|---|
| glTF | Every used extension it leaves unread, such as `KHR_materials_sheen`, `iridescence` and `anisotropy` | The rest of the file |
| glTF | `KHR_materials_variants`, naming the variants and the materials that only they use | The default materials |
| glTF | A transmission texture | Opaque, since X3D has no per-texel transmission |
| glTF | A file with several scenes | |
| Assimp | Height, displacement and reflection maps | |
| USD | A mesh with animated points | Its first shape |
| USD | The bias of colour textures | Ignored |
| USD | A variant set with more than one variant, naming those left out | The selected variant |
| USD | A UsdPreviewSurface network input connected to a node it cannot follow, or an `ior`, clearcoat or `opacityThreshold` connected to a texture | The value written beside the connection, else the default |
| USD | MaterialX node graphs | As far as tinyusdz reads MaterialX |
| USD | A DomeLight with an image, naming the image; `DomeLight_1` and `PortalLight`; NURBS, tetrahedral meshes and volumes | Dropped |
| USD | The colour, distance and falloff of `ShadowAPI` | Ignored |
| FBX | Whether a light casts shadows, which Assimp does not say | No light casts shadows |
| glTF | The images of a clearcoat, by name | Dropped with the coat |

Other rules:

- A glTF volume is read as a tint of the transmissive surface. The first node that shows the
  material scales the thickness, and a thickness texture counts as half the factor.
- With Assimp, a file with cameras, lights or animations and no mesh imports as that; Assimp's own
  stand-in mesh for a bare skeleton is off. Its synthetic root node stays when a camera, light,
  animation channel or skin targets it.
- Assimp walks the node tree with an explicit stack, so any depth is read. USD stops at
  `kMaxNestingDepth` (1000) levels, where the emitter cuts anyway.

## X3D mapping

`emitDocument()` (`ImportEmit.cpp`) builds this graph. Every node DEF follows
the source name, made valid and unique by `NameAllocator` ([Authoring](authoring.md)).
A hierarchy deeper than `kMaxNestingDepth` (1000) levels is cut there, with a
warning in the report.

| ImportScene | X3D |
|---|---|
| Node | `Transform` (translation, rotation, scale; a sheared matrix through `scaleOrientation`) |
| Hidden node | `Transform.visible FALSE`; lights below it get `on FALSE`, and skinned meshes `Shape.visible FALSE` |
| Animated visibility | `BooleanSequencer` routed to the same fields |
| Triangles without normals | `normalPerVertex FALSE` (glTF, and polygonal USD meshes) |
| Unskinned glTF triangles with `NORMAL` and `TANGENT` | X3D 4.1 `Tangent` on the `IndexedTriangleSet`. The fourth component keeps the bitangent sign, including for normalized signed bytes and shorts from `KHR_mesh_quantization`. |
| Mesh | `Shape` with `IndexedTriangleSet`, `IndexedLineSet` or `PointSet`; `Coordinate`, `Normal`, `ColorRGBA` |
| `KHR_gaussian_splatting` points, splat captures | X3D 4.1 `GaussianSplats` (DEF/USE shared; the document version becomes 4.1), counted in `EmitReport::splats` ([Gaussian splats](extract-splats.md)) |
| UV sets | `TextureCoordinate`, or `MultiTextureCoordinate` with `mapping` `uv<n>` when a material uses more than one set |
| Metallic-roughness material | `PhysicalMaterial` with base, metallic-roughness, normal, emissive and occlusion textures |
| Phong material | `Material` with diffuse, specular, shininess, ambient, normal, emissive and occlusion textures |
| Unlit material, lines and points | `UnlitMaterial` (base colour as emissive). Linear colours, vertex colours and colour animation are sRGB-encoded, because X3D shows an UnlitMaterial colour as it is ([ADR-0027](../../explanation/decisions/0027-reference-lighting-evaluator.md)) |
| Alpha mode, cutoff | `Appearance.alphaMode`, `alphaCutoff` |
| Double-sided | `solid FALSE` |
| Texture | `ImageTexture` with `TextureProperties` for filters and wrap modes; DEF/USE shared |
| Camera | `Viewpoint` or `OrthoViewpoint` at its node |
| Light | `DirectionalLight`, `PointLight` or `SpotLight` at its node, `global TRUE`; `shadows TRUE` for a USD light with `ShadowAPI`, unless `inputs:shadow:enable` is false |
| USD DomeLight without an image | X3D 4.1 `EnvironmentLight` with constant `diffuseCoefficients` and a white cube for reflections (the document version becomes 4.1) |
| USD normal map with a scale and bias other than 2 and −1 | A new image with the scale and bias applied. Normals beyond [−1, 1] are clipped, with a warning. It needs an image decoder; without one the image is used as it is and reported |
| Skin | `HAnimHumanoid` (version 2.0 by default): `HAnimJoint` tree, `HAnimSegment`, skin `Coordinate` and `Normal`, per-joint `skinCoordIndex`/`skinCoordWeight`, scaled to add to 1 for each vertex; `skeletalConfiguration` `CUSTOM` with the bind pose in the `jointBinding*` fields |
| Copyright notice (glTF `asset.copyright`; Collada through Assimp) | `<meta name="rights">` |
| Animation | one `TimeSensor` per animation (loops); `PositionInterpolator`, `OrientationInterpolator`, `ScalarInterpolator`, `ColorInterpolator` and `ROUTE`s to the target fields |
| Morph weights | `CoordinateInterpolator` and `NormalInterpolator` over the morphed points, keyed at the weight keys; with `liveMorphs`, [HAnimDisplacer nodes](#live-morph-targets) |

The glTF reader warns about tangents on points or lines, a missing normal
stream or an unsupported tangent accessor. If a direction is zero, a component
is nonfinite or more than 0.0005 outside [−1, 1], or the sign differs from ±1, the emitter
drops the whole tangent stream and keeps the triangles. `EmitReport` lists these
drops and tangents omitted from skinned meshes. Smaller excesses are clamped. The importer ignores
tangent morph deltas.

`ImportOptions::autoplay` (`--autoplay`) picks which TimeSensors start enabled:
the first (default), all or none. A host starts another by setting its
`enabled`. STEP keys become a doubled key, and CUBICSPLINE curves and colours
(X3D blends colour in HSV) are sampled at `samplesPerInterval` linear steps
per key interval.

### BVH

The reader accepts one `ROOT` hierarchy and one `MOTION` block.

| BVH content | X3D field or node |
|---|---|
| `ROOT` and `JOINT` | `HAnimJoint` nodes in `HAnimHumanoid.skeleton`, also referenced by `HAnimHumanoid.joints`. The source joint name is kept in `name` |
| `OFFSET` | `HAnimJoint.center`, accumulated along the hierarchy and converted to metres |
| `End Site` | `HAnimSite` under its parent joint, also referenced by `HAnimHumanoid.sites`. Its `translation` is the cumulative endpoint in metres |
| `Frame Time` | `HAnimMotion.frameDuration` in seconds |
| `CHANNELS` and frame columns | One `HAnimMotion` in `HAnimHumanoid.motions`. `joints`, `channels`, and `values` follow source order. Position values are converted to metres and Euler values stay in degrees |
| Length unit | `ImportOptions::bvhMetresPerUnit` scales offsets and position values. It must be finite and positive and defaults to `0.01` |
| Playback | `--autoplay none` sets `HAnimMotion.enabled` to false. Each pose lasts one frame interval. Set `HAnimMotion.loop` to repeat the clip |

Joint names must be unique and contain no commas or whitespace. The name
`IGNORED` is reserved by `HAnimMotion`. The reader rejects unknown or repeated
channels, nonfinite values, nonpositive frame counts or frame times, and wrong
frame counts or row widths. Each nonblank motion row contains one complete frame.

### Approximations

`EmitReport::warnings` counts each of these:

| Case | What happens |
|---|---|
| Negative light intensity | clamped to 0. Intensity above 1 is kept: X3D 4.0 intensity is [0,∞), and the exporter writes it unchanged |
| Light or emissive colour outside [0,1] | clamped |
| Field of view outside (0, π) | replaced by π/4 |
| Animated value outside its X3D range | clamped |
| `KHR_materials_transmission` factor | `PhysicalMaterial.transparency` with `alphaMode BLEND`. The share let through is factor × (1 − r²)² × luminance of the tint, where r = (ior − 1)/(ior + 1) and the tint is the base colour times the volume's absorption. The background is not refracted or blurred. A MASK material stays a cut-out |
| Animated visibility of a light or skinned mesh with several hidden or animated ancestors | keeps its static state |
| Texture on a set the mesh lacks; Phong-only slot on a PBR material and the reverse | texture dropped |
| Triangles with out-of-range indices | dropped |
| Joint matrix, or animated node, with shear | approximated by translation, rotation and scale |
| Singular inverse bind matrix | rest pose used |
| Mirrored joint, or a joint bound with a mirroring matrix | negative scale kept, which `--verify` reports: a joint's scale and binding scale are positive in X3D |
| Joint bound differently by two skins | first binding used |
| Skins with no shared joint whose joints have the same common ancestor | emitted as one humanoid |
| Clearcoat; an index of refraction other than 1.5; the strength and colour of `KHR_materials_specular` on a material that is not all metal | dropped (see `materialGlsl` below), and their images named |
| Skinned mesh without weights; skinned points | left in the bind pose |
| Morph targets | approximated: the points and normals hold the file's weights and their animation, and no field holds a weight. Target names are dropped and listed. With `liveMorphs` only the normals of targets are dropped |
| glTF spot light with an inner cone smaller than the outer | approximated: X3D fades linearly with the angle between the two, glTF by the square of (cos θ − cos outer)/(cos inner − cos outer). The angles are kept |
| Weight channel on a node without morph targets; channel with no X3D target | dropped |

Values X3D materials cannot hold (ior, clearcoat, the specular workflow,
the factors of `KHR_materials_specular`, opacityMode) stay in `ImportResult::scene`. `materialGlsl(material)` returns
the canonical `runtime/import/shaders/usd_preview_surface.frag` with that
material's values baked in as constants (`--emit-glsl`). GLSL has no NaN or
infinity literal, so a NaN parameter bakes as `0.0` and an infinite one as
±`FLT_MAX`. See
[ADR-0043](../../explanation/decisions/0043-usd-material-portable-glsl-seam.md).

## Live morph targets

`ImportOptions::liveMorphs` (`--live-morphs`, `x3d_import_options.live_morphs`) keeps
morph targets as `HAnimDisplacer` nodes, so that a Script, a ROUTE or a host can set their
weights after the import. It is off by default.

| Source | X3D |
|---|---|
| Mesh with morph targets | An `HAnimSegment` around the Shape, which shares its `coord` and holds the displacers |
| Skin with morph targets | Displacers on the `HAnimHumanoid`, which move the skin before its joints do. The document version becomes 4.1 |
| Target | One displacer for each primitive: `name` is the target's name, or `Target` and its number; `coordIndex` lists the points it moves |
| Weight | `weight`, starting at the node's or mesh's weight |
| Weight animation | One `ScalarInterpolator` for each target, routed to the `weight` of each of its displacers |
| Normals of a target | Dropped, with a warning: a displacer moves points only, so the lighting keeps the normals of the base mesh. A mesh without normals is shaded from its moved points |

## HAnim import

`ImportOptions::hanim` (`--hanim`) opts into standard joint names and a
Y-up, metre-scale humanoid rest frame. `EmitOptions::hanim` applies the same
conversion when emitting an `ImportScene` directly. Each option defaults
to false.

| Input or field | Behaviour |
|---|---|
| Source joint name | Matches canonical HAnim names or Mixamo, CMU BVH, and VRM humanoid bone identifiers. Matching ignores case and any namespace before the final colon. |
| `HAnimJoint.description` | The original, unmodified source node name. |
| Unmapped name | The original name remains in `HAnimJoint.name`. The import report lists it under `emit.warnings`, along with duplicate names produced by mapping. |
| `HAnimHumanoid.loa` | The highest level whose required joints each occur once under their expected parents. A missing, duplicated, or misplaced `humanoid_root` gives −1. |
| Rig frame | The importer transfers ancestor rotations and scales within the selected scene to the joints at the top of the skeleton, skin coordinates, normals, morph keys and the animation of those joints. The humanoid keeps its rest position, and animation routes continue to target the source transforms and joints. |
| Uneven rig scale | Extra joints named `…_Basis` hold it above the skeleton, listed last in `joints`. A standard root joint is then no root, so `loa` is −1. The importer reports a warning. |
| Mirrored rig frame | Joint scales have to be positive, so the skeleton becomes its mirror image. Rigid content in segments and sites is mirrored back by a Transform. |
| Singular rig frame | The importer keeps the source basis and reports a warning. |
| BVH capture | Joint names and LOA map the same way, and the HAnimMotion `joints` list names the mapped joints. A BVH skeleton has no skin, so its rest frame is not rebased. |
| glTF HAnim identity extras | The mapped names and LOA replace the names and LOA from `extras.x3d.hanim`. |

A BVH collar distinguishes an anatomical shoulder from a Mixamo shoulder.
For VRM thumbs, the presence of `thumbIntermediate` on that side selects
the VRM 0.x convention. Other thumbs use VRM 1.0 bone identifiers.

The mapping keeps the source skeleton structure. Use `x3d validate` or
`sdk::validateHAnim` to check its
[names, required joints, and anatomical parentage](hanim.md#standard-names-and-levels-of-articulation).

## Textures

`planTextures()` (`TexturePlan.cpp`) writes each referenced image once, named
by content hash, to `<assetsRoot>/assets/`, and gives `emitDocument()` a url
relative to the output document. PNG and JPEG bytes are copied unchanged
unless `recompress` is set. Raw embedded pixels (Assimp) are written as PNG.
Other images are decoded with `ImportOptions::decoder` (for example the stb
`TextureResolver`) and written as PNG; WebP, and every other image when there is no decoder, is copied as it
is and listed in `TexturePlanReport::notWebSafe`.

PhysicalMaterial reads roughness from green and metallic from blue of one
image, and every material reads opacity from the alpha of its base texture. A
USD or Assimp material that keeps these in separate images, or in other
channels, names an `ImportScene::packed` texture instead: four channels, each
from an image with a scale and bias. `planTextures()` decodes the images and
writes one PNG at the size of the largest. Without a decoder, or past 2³⁰
packed texels per model, the material uses the roughness (or base) image as it
is, and `TexturePlanReport::unpacked` names it. Each missing image is listed
once in `TexturePlanReport::missing`.

External texture paths are confined like Inline urls ([ADR-0038](../../explanation/decisions/0038-local-resolver-path-confinement.md)):
an absolute path, or one that resolves (after `..` and symlinks) outside
`ImportOptions::textureRoot` (by default the model's directory), is not read
and is listed in `TexturePlanReport::failed`. `textures = false`
(`--no-textures`) writes no images and no `ImageTexture` nodes.

## CLI

```
x3d import <model> -o <output> [options]
x3d import --list-backends
```

The rules every command shares are on [CLI suite](cli-suite.md#commands).

| Option | Does |
|---|---|
| `-o <output>` | Output file; the encoding follows the extension (`.x3d`, `.x3dv`, `.x3dj` or `.json`; `.wrl` is a usage error, so `x3d convert` the result for VRML97). Missing directories are created after a successful import |
| `-f xml\|vrml\|json` | Output encoding, needed for stdout (`-o -`, or no `-o`) |
| `--assets-dir <dir>` | Where `assets/` goes (default: the output's directory) |
| `--texture-root <dir>` | Read external texture files only inside `<dir>` (default: the model's directory) |
| `--no-textures`, `--recompress` | As above |
| `--profile auto\|interchange\|interactive\|immersive\|full` | `auto` (default) picks the smallest of these whose components and size limits (such as 15,000 indices) hold the document. When none does, it picks the smallest with the components and warns with the first limit exceeded |
| `--backend <name>` | Force a backend |
| `--bvh-unit m\|cm\|mm\|in\|ft` | Source length unit for BVH offsets and position channels (default `cm`) |
| `--hanim` | Apply standard joint names and a Y-up, metre-scale humanoid rest frame |
| `--live-morphs` | Keep morph targets as [HAnimDisplacer nodes](#live-morph-targets) instead of baking their weights |
| `--autoplay first\|all\|none` | Which animations start enabled |
| `--samples <n>` | Samples per key interval for sampled curves (default 8) |
| `--emit-glsl <dir>` | Write `<material>.frag` per material |
| `--verify` | Re-read the written document and check its reader, structural, and ROUTE diagnostics |
| `--stats` | Print counts to stderr |
| `--report <file>`, `--fail-on-loss` | [Loss report](cli-suite.md#loss-report) as JSON, and exit code 4 when something was dropped |
| `--list-backends` | List this build's backends and their extensions |

Exit codes: 0 ok, 1 usage error, 2 import or I/O failure, 3 `--verify` found
issues, whatever was dropped, 4 something was dropped and `--fail-on-loss` was given. The CLI links the Assimp and USD backends when they are built. For
texture decoding it uses stb when available, or the standalone KTX2 resolver
in a KTX2-only build. Steps are in
[Import a model](../../how-to/import-a-model.md).

## Inline and InlineGeometry urls

`runtime/import/ImportInlineResolver.hpp` (header-only; `sdk::meshInlineResolver`)
returns an `InlineResolver` for local files, so an X3D 4.1 InlineGeometry can name a `.glb`
directly, or an Inline a `.spz` or, with the optional backends, OBJ, STL, PLY or USD.

| Url | Loaded as |
|---|---|
| One that a backend in the given registry claims | Imported with `textures = false`; the document becomes the loaded scene |
| Any other local file | X3D, through `parseFile` with the same resolver, so nested documents load mesh files too |
| A document that contains itself, or a remote url | Skipped |

Its second argument, an `InlineObserver`, is called with each loaded file, the
document with its warnings, and the `ImportReport` of a model file. The third loads the
EXTERNPROTOs of those documents; `makeLocalFileProtoResolver(observer)` is the parser's own loader
with an observer of each file that gave a prototype.

Paths are confined as for the parser's local loader (ADR-0038). Pass the resolver to the
`parseFile` overload that takes loaders, or to `SessionOptions::inlineResolver` for run-time loads.
The `x3d` CLI parses its inputs this way.

For hosts that fetch bytes themselves, `assetResolversWithGltf(assets, ...)`
(`sdk::assetResolversWithGltf`) returns the same pair of loaders as
`x3d::codec::assetResolversFrom`, with an Inline loader that also reads glTF
and splat captures.
A `data:model/gltf…` url, or a url ending in `.gltf` or `.glb` whose bytes are
glTF (GLB magic, or a JSON object not rooted at `"X3D"`), is imported in memory
by `importGltf(bytes, name, baseDir, assets)`. A url ending in `.spz` or `.ply`
whose bytes are a splat capture goes through `importSplats(bytes, name)`. Anything else is parsed as X3D,
and its nested Inlines come back to the same loader. Nothing is written to
disk and nothing is read from the file system:

| Model part | Result |
|---|---|
| External buffer, external `schemaUri` | Fetched through `assets` as `AssetKind::Inline`, resolved against the model's directory. Pending makes the Inline pending. |
| External image | `ImageTexture` url resolved against the model's directory; the host's texture resolver fetches it. |
| Embedded image (GLB chunk or data: uri) | `ImageTexture` with a base64 `data:` url of the encoded bytes. |
| `data:` model | Decoded in place; its relative uris resolve against the including document's directory. 3D Tiles hands embedded b3dm and i3dm GLBs over this way. |

The loader keeps its own url stack, so a document that includes itself is
rejected as an Inline cycle. The C ABI uses it for every document, and
`x3d_cpu_raster` for the scene it draws. `io::file::makeFileDocumentResolver(root)`
is its `assets` for local files, and `extract::makeDataUrlResolver()` hands the
embedded images to a texture decoder. `x3d_scene_run` uses `sdk::meshInlineResolver`.

## Tests

| Test | Covers |
|---|---|
| `x3d_import` (`runtime/import/tests/`, behavior suite) | registry, emit mapping and warnings, texture plan, material GLSL, BVH motion playback, splat captures, the glTF backend (including HAnim identity extras and `KHR_gaussian_splatting` exported and read back), the round-trip oracle, `meshInlineResolver` (an InlineGeometry naming a glb, directly and from a nested document), and `assetResolversWithGltf` (pending buffers, texture urls, a glb nested in a fetched document, a data: model) |
| `x3d_import_assimp`, `x3d_import_usd` (`import` preset, GitHub `variants` job) | each backend on fixtures, USD composition, shapes and packed images (`usd_stage_test.cpp`), Assimp against glTF on `twobox.glb`, and round trips through Assimp |
| `x3d_cli_test` | `x3d import` options, exit codes, and `extract` → `import` |

The round-trip oracle compares world-space triangles, colours, lights, and the
bound camera at the same playback times before export and after import.

## Key files

| Source | Role |
|---|---|
| `runtime/import/AssetImport.hpp` | `importFile`, `importGltf`, `importSplats`, `importScene`, options, report |
| `runtime/import/ImportScene.hpp` | Intermediate representation |
| `runtime/import/ImportSource.hpp` | `ImportSource`, `BackendRegistry` |
| `runtime/import/ImportEmit.cpp` | X3D emission |
| `runtime/import/TexturePlan.cpp` | Image output |
| `runtime/import/MaterialGlsl.cpp`, `shaders/` | Per-material GLSL |
| `runtime/import/gltf/CgltfSource.cpp` | glTF backend |
| `runtime/import/bvh/BvhSource.cpp` | BVH backend |
| `runtime/import/splats/SplatSource.cpp`, `Zstd.c` | Splat captures; the vendored Zstandard decoder under `x3d_` symbol names |
| `runtime/import/assimp/AssimpSource.cpp` | Assimp backend |
| `runtime/import/usd/UsdSource.cpp`, `UsdFiles.cpp`, `UsdCompose.cpp`, `UsdStage.cpp`, `tinyusdz.patch` | USD backend |
| `runtime/import/SidecarFile.hpp` | Confinement of the files a model names (glTF, Assimp, USD) |
| `runtime/import/ImportInlineResolver.hpp` | `meshInlineResolver` (local files) and `assetResolversWithGltf` (host-fetched bytes): Inline loaders that import glTF, splats and mesh files |
| `cmake/x3d/import.cmake` | Optional backends and tests |
| `tools/x3d_cli/import.cpp` (`cmdImport`) | `x3d import` |

## Related

- [ADR-0078: Mesh import is an SDK component](../../explanation/decisions/0078-mesh-import-in-the-sdk.md)
- [ADR-0044: Asset-Import Backend Selection — Priority Registry + cgltf glTF Path](../../explanation/decisions/0044-asset-import-backend-selection.md)
- [ADR-0043: USD Material Port — UsdPreviewSurface Ceiling & Portable-GLSL Seam](../../explanation/decisions/0043-usd-material-portable-glsl-seam.md)
- [glTF export](gltf-export.md)
- [CLI suite](cli-suite.md)
