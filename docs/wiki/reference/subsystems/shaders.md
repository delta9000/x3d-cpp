---
title: Shaders
summary: "§31 shaders end to end: selectShader picks each Appearance's first valid GLSL ComposedShader/ProgramShader and SceneExtractor puts it on RenderItem::shaderProgram; ShaderSystem emits isSelected/isValid and handles activate; ShaderUniformVocabulary + buildBindingPlan classify uniforms; ShaderTranslate rewrites the GLSL for WebGPU, wgpu and Vulkan; all four example renderers run the program."
tags: [subsystem, shaders, extract, composedshader, vocab, binding-plan]
updated: 2026-12-24
related:
  - ../../explanation/architecture.md
  - materials.md
  - extract-textures.md
  - ../../explanation/decisions/0021-material-shader-design.md
  - ../../explanation/decisions/0134-scene-glsl-through-naga.md
---

# Shaders

## Purpose

This subsystem carries §31 programmable shaders from the scene graph to a renderer. `selectShader()` (`runtime/events/ShaderExtract.cpp`) chooses each Appearance's program, `SceneExtractor` puts it on `RenderItem::shaderProgram`, and `ShaderSystem` (`runtime/events/ShaderSystem.hpp`) reports the choice to the scene as `isSelected`/`isValid` events. A consumer binds the program and calls `buildBindingPlan()` to classify each uniform name into three buckets: vocab match (a known semantic from the vocabulary header), author field (a `<field>` declared on the shader), or unrecognized (a diagnostic with a nearest-vocab suggestion).

## Selection and sources (§31.2.2.3, §31.2.4)

`selectShader(appearance, authorFields, ShaderOptions)` walks
`Appearance.shaders` in order and returns the first candidate that is:

1. a `ComposedShader` (ShaderPart children) or `ProgramShader` (ShaderProgram
   children) — `PackagedShader` and other nodes are skipped;
2. in language `GLSL` (case-insensitive) — HLSL/Cg candidates stay inert, as
   §31.2.2.3 permits;
3. fully sourced: each part's inline body (`sourceCode`, filled from the XML
   CDATA for ShaderPart and ShaderProgram), else its first url that resolves.
   `data:` urls (RFC 2397, percent-encoded or `;base64`) decode in the SDK;
   other urls go to `ShaderOptions::resolver` with `AssetKind::Shader`, and a
   Pending result marks the candidate `pending`. `load` FALSE skips the urls;
4. valid according to `ShaderOptions::validator` — the host's compile check.
   The default, `structuralShaderValidation()`, wants one VERTEX and one FRAGMENT
   part and at most one part of each other type (GEOMETRY, TESS_CONTROL,
   TESS_EVALUATION). The SDK cannot compile GLSL, so a host that can should
   supply its own, and a host that cannot run a stage should report the program
   invalid so selection moves on. A host whose compiler answers later returns
   `pending`. Selection then passes over the candidate and `ShaderSystem` asks
   again on each tick.

The result lists the candidates it evaluated (with each host error) and, when
one wins, the assembled `ShaderProgramDesc`. With no winner the item keeps the
fixed-function material path.

`ShaderOptions` lives on `MeshBuildOptions::shaders`. `RuntimeSession` hands the
same options to `attachStandardRuntime()`, so the extractor and `ShaderSystem`
agree on the selection.

## Events and updates (§31.3.2)

`ShaderSystem` attaches to every Appearance, shader and part. Listeners for
the same role share a fixed list of field names. Each listener tracks
its own node. The system re-runs selection after a write to
`Appearance.shaders`, a shader's `parts`/`programs`,
or a part's `url`/`load`/`sourceCode`/`type`, after `activate` TRUE, after an
[autoRefresh](system-asset-io.md#autorefresh), and each tick while a url or a
compile verdict is Pending. `RuntimeSession::revalidateShaders()` checks every
program again, for a host whose compiler became available after the first tick.
It emits:

- `isValid` for each evaluated candidate when first evaluated, when its validity
  changes and after every `activate` TRUE (nothing while its url or verdict is
  Pending);
- `isSelected` TRUE when the shader becomes the selection of at least one
  Appearance and FALSE when it stops being selected anywhere.

- A `ShaderPart` edit compiles the part at once. A `ComposedShader` keeps
  drawing its linked program until `activate` TRUE links the parts again (an
  interpretation recorded in the [requirements
  audit](../x3d4-requirements-audit.md#shader-selection-and-execution-2026-10-10)).
- On the extraction side, shaders, parts and programs are appearance-subtree
  nodes.
- Scalar and array uniform events, Script directOutput writes, source edits,
  and emitted outputs reach `delta()` as `updatedMaterial`, and
  `refreshMaterial()` re-selects.
- Replacing an SFNode or MFNode author field triggers a replacement snapshot
  that rebuilds dependencies on its new subtree.
- The `attrib` children of composed geometry, ElevationGrid, and line and
  point sets are extracted separately from the
  uniform binding plan.
- `MeshData::vertexAttributes` contains one stream per supported
  `FloatVertexAttribute`, `Matrix3VertexAttribute`, or
  `Matrix4VertexAttribute`, with its authored `name`, scalar `components`
  count (1–4, 9, or 16), and vertex-major float `values`.
- Values are expanded in lockstep with mesh positions using the coordinate
  vertex index (including `coordIndex`), or the grid vertex of an ElevationGrid.
- A renderer binds these named streams as vertex attributes;
  `ShaderBindingPlan` remains a uniform classifier and does not bind vertex
  inputs.

## Key files

| File | Role |
|---|---|
| `runtime/events/ShaderExtract.hpp`, `runtime/events/ShaderExtract.cpp` | `selectShader()` — §31.2.2.3 selection, part source resolution, field values and `structuralShaderValidation()` |
| `runtime/extract/ShaderDataUrl.cpp` | Base64 and percent decoding for `data:` URLs |
| `runtime/geometry/ShaderOptions.hpp` | `ShaderOptions` (resolver, compiler and validator), `ShaderValidation` and the default validator declaration |
| `runtime/events/ShaderSystem.hpp` | `isSelected` / `isValid` events and `activate`; attached by `attachShaders()` / `attachStandardRuntime()` |
| `runtime/geometry/RenderItemShader.hpp` | Defines `ShaderStageDesc` and `ShaderProgramDesc` for stage validation and forward-declares `ShaderFieldBinding` |
| `runtime/geometry/RenderItem.hpp` | Defines `ShaderFieldBinding` and `TextureRef`. Include it to construct a program or access its field bindings. |
| `runtime/geometry/X3DFieldValue.hpp` | `X3DFieldValue` variant covering all non-node SF types — `float`, `int`, `bool`, `SFColor`, `SFColorRGBA`, `SFVec2f/3f/4f`, `SFMatrix3f/4f`, `SFString` |
| `runtime/extract/ShaderUniformVocabulary.hpp` | `kVocabulary[]` constexpr table + `UniformSource` enum — the typed portability surface |
| `runtime/extract/ShaderTranslate.hpp` | `translateShader()`: a program as GLSL 4.50 for hosts without OpenGL ([below](#translation-for-webgpu-wgpu-and-vulkan)) |
| `runtime/extract/GlslPreprocessor.hpp` | Tokens of a GLSL stage after its directives and macros, within fixed bounds |
| `runtime/extract/ShaderUniformData.hpp` | `shaderUniformData()`: the uniform buffer of a translated program for one placement and view |
| `runtime/extract/ShaderBindingPlan.hpp` | `buildBindingPlan()` — classifies uniforms; `BindingEntry`, `ShaderBindingPlan`, `nearestVocabSuggestion()` |

## Extraction descriptors

```cpp
// runtime/geometry/RenderItemShader.hpp
struct ShaderStageDesc {
  enum class Stage { Vertex, Fragment, Geometry, TessControl, TessEval };
  Stage stage;
  std::string source;      // GLSL source text
  std::string entryPoint;  // default "main"
};

struct ShaderFieldBinding;
struct ShaderProgramDesc {
  std::vector<ShaderStageDesc>    stages;      // resolved source per part, in order
  std::vector<ShaderFieldBinding> fields;      // author <field>s with current values
  std::string language;                        // "GLSL"
};

// runtime/geometry/RenderItem.hpp
struct ShaderFieldBinding {
  std::string name;        // uniform name matching the <field> name attribute
  X3DFieldType type;       // the declared X3D field type
  X3DFieldValue value;     // typed value from the DynamicFieldStore (SF fields)
  AccessType access;       // inputOutput / initializeOnly /...
  std::vector<X3DFieldValue> elements; // MF fields: one SF value per array element;
                                       // SFImage/MFImage: int[] (Annex I Table I.3)
  std::vector<TextureRef> textures;    // SFNode/MFNode fields: the texture nodes, resolved
};
```

A non-null `ShaderProgramDesc` on a `RenderItem` signals the consumer to bind the author program instead of the fixed-function material path. Only a selected, valid program reaches the item. C hosts read the same descriptor and the vertex attribute streams, and set the part resolver and validator, through the [C API](../c-api/render-feed.md#shader-programs).

- Field values: SF scalar, vector, colour and matrix types map directly;
  SFDouble/SFTime narrow to float, SFRotation becomes `(x, y, z, angle)` and
  the double vectors/matrices narrow to float. An X3D 4.1 SFQuaternion becomes
  a float `(x, y, z, w)`.
- MF fields with a GLSL array form (numeric, vector, colour, rotation and
  matrix types) fill `elements`, one value per array element in the same form.
- SFImage and MFImage fields fill `elements` with ints, the Annex I Table I.3
  `int[]`: width, height, component count, then one int per pixel with its
  components most significant first (`0xRRGGBB` for three); an MFImage lists
  its images one after another.
- `uniformFieldType(type)` names the type whose value form a field takes
  (SFTime gives SFFloat, SFRotation SFVec4f, SFImage MFInt32), or nothing for
  a type without a uniform form (MFString, node and enumeration fields).
- SFString and MFString have no GLSL form (Table I.3) and stay empty.
- SFNode/MFNode fields fill `textures` with their X3DTextureNodes (other nodes
  are skipped), resolved through the session `TextureResolver` like material
  textures. Annex I Table I.2 gives the sampler: an X3DTexture2DNode binds to
  `sampler2D`, an X3DTexture3DNode (`TextureRef::Source::Tex3D`) to
  `sampler3D` and an X3DEnvironmentTextureNode (`Source::Cube`, including a
  GeneratedCubeMapTexture's `generatedCube`) to `samplerCube`; an MFNode field
  is an array of them.
- Nodes held by author fields are part of the appearance's dependency index,
  so a write to the field or an edit inside its texture refreshes the program
  on the next delta.
- `buildBindingPlan()` matches an array uniform reported as `name[0]` to the
  field `name`.
- Author fields, node-valued ones included, are read from every encoding
  (XML, Classic VRML, JSON) and written back by every writer.
- The n-th row of an SFMatrix3f or SFMatrix4f field is the n-th column of the
  GLSL matrix, so the translation of an SFMatrix4f lands where GLSL expects it.
- A RenderedTexture held only by a shader field is not drawn and samples white.
  `USE` one that the scene also holds elsewhere
  (finding SHADER-FIELD-RENDERED-TEXTURE).
- Both reference hosts bind all of these; the stages each host runs are under
  the PoC consumer and the CPU host below.

## ShaderUniformVocabulary

`runtime/extract/ShaderUniformVocabulary.hpp` defines `kVocabulary[]` — a `constexpr` table of `VocabEntry { name, UniformSource, X3DFieldType glsl_type, bool is_array, doc }`.  The `UniformSource` enum covers every uniform a consumer would plausibly need to populate from SDK-managed state:

| Group | Examples |
|---|---|
| Transform matrices | `modelViewMatrix`, `projectionMatrix`, `normalMatrix`, `modelMatrix`, `viewMatrix`, `textureMatrix` |
| Lights | `numLights`, `lightColor[]`, `lightDirection[]`, `lightAttenuation[]`, `lightAmbientIntensity[]`, `lightBeamWidth[]`, `lightCutOffAngle[]` |
| Material (Phong) | `diffuseColor`, `specularColor`, `shininess`, `ambientIntensity` |
| Material (Physical) | `baseColor`, `metallic`, `roughness` |
| Material (shared) | `emissiveColor`, `occlusionStrength`, `normalScale`, `transparency`, `alphaMode`, `alphaCutoff` |
| Texture samplers | `baseColorTex`, `diffuseTex`, `normalTex`, `emissiveTex`, `occlusionTex`, `metallicRoughnessTex`, `shininessTex`, `ambientTex` |
| Texture presence flags | `hasBaseColorTex`, `hasDiffuseTex`, `hasNormalTex`, … |
| Environment / IBL slots | `envDiffuse`, `envSpecular`, `envSH`, `brdfLUT`, `envIntensity`, `envRotation` (fed by `EnvironmentLightDesc`; see below) |
| Fog | `fogColor`, `fogType`, `fogVisibilityRange` |
| Clip planes | `numClipPlanes`, `clipPlane[]` (eye space; bound by the PoC for author programs, which clip themselves) |
| Per-frame | `time`, `viewportSize`, `nearFar` |

The vocabulary is a superset of what the PoC consumer binds. New names are added here first.

`kAliases[]` adds the names that scenes written for other browsers use: X_ITE's `x3d_*` uniforms and structs (`x3d_ModelViewMatrix`, `x3d_LightSource[]`, `x3d_Material`, `x3d_Texture2D[]`, ...), Castle Model Viewer's `castle_*` matrices, X3DOM's `viewProjectionMatrix`, `viewMatrixInverse` and `eyePosition`, and OpenGL 2's `gl_ModelViewMatrix` family. `findUniform(name)` resolves a name of either table. The binding plan uses it, so the hosts that ask the driver for uniforms see the aliases too; the GL PoC uploads those whose value it already has.

## buildBindingPlan

```cpp
// runtime/extract/ShaderBindingPlan.hpp
ShaderBindingPlan buildBindingPlan(
    const std::vector<std::pair<std::string, int>> &declaredUniforms,
    const ShaderProgramDesc &program);
```

`declaredUniforms` is the list of `{name, location}` pairs from driver introspection (e.g. `glGetActiveUniform`).  For each uniform:

1. Vocab match — name found in `kVocabulary[]`; `BindingEntry::source` = the `UniformSource` enum value; consumer uses this to locate the SDK-managed datum.
2. Author field — name found in `program.fields` (the `ShaderFieldBinding` list from the `DynamicFieldStore`); `isAuthorField = true`; consumer reads the `X3DFieldValue` directly.
3. Unrecognized — neither; `unrecognized = true`; `nearestVocabMatch` is computed via Levenshtein edit-distance (threshold: `len/3 + 1`, catches typos and camelCase drift); a diagnostic string is appended to `ShaderBindingPlan::diagnostics`.

The result `ShaderBindingPlan::entries` is a classified, ordered list parallel to `declaredUniforms`.

## Translation for WebGPU, wgpu and Vulkan

Authors write GLSL for OpenGL and WebGL: versions 1.x to 3.x or GLSL ES, loose
uniforms, samplers bound by name and OpenGL's clip space. Shader compilers for
newer APIs reject all of these. `translateShader(program)` rewrites a program
with one VERTEX and one FRAGMENT stage as GLSL 4.50 in the Vulkan form, which
naga, glslang and Slang read:

| Author's text | Rewritten |
|---|---|
| Directives and macros | Run by the translator. `GL_ES` and the usual extension macros are defined |
| `attribute`, `varying`, `gl_FragColor`, `gl_FragData[0]`, `texture2D`, `gl_Vertex`, ... | Inputs and outputs with a location, and `texture()` |
| Uniforms of both stages | One std430 read-only buffer at set 0, binding 0. `ShaderTranslation::uniforms` lists the offset, type and source of each |
| `sampler2D`, `sampler3D`, `samplerCube` | Set 1: the texture at binding 2k, its sampler at 2k + 1. Functions with sampler parameters are repeated per sampler |
| `gl_Position`, `gl_FragCoord`, `gl_FragDepth`, `dFdy` | Converted between OpenGL's conventions and a target whose first row is the top, with a forward or reversed depth range |
| `gl_PointSize`, `gl_PointCoord` | A second vertex stage that draws each point as a square |
| `switch` fall-through, `modf`, `outerProduct`, `matrixCompMult`, `isnan`, `isinf` | Equivalent code. naga's front end has none of these |

A vertex input reads the mesh's named vertex attribute stream, else the stream
its name stands for (`aPos`, `position`, `x3d_Vertex`, `castle_Vertex`, `gl_Vertex` and the
like), else zeros. `shaderUniformData()` fills the buffer: author fields first,
then vocabulary names and aliases, then the initial value in the source, then
zeros. The lights are the ones in scope of the placement, at most eight, with
the headlight last.

Not supported: GEOMETRY and tessellation stages, uniform blocks, shadow, integer
and array samplers, and author structs that contain a `mat2`. A program with one
of these is refused with a message, and selection moves to the next shader.
Uniforms for EnvironmentLights stay at zero, integer vertex inputs read zeros, and
`gl_InstanceID` is 0, also for particles.

Source text is untrusted. The translator bounds source size, tokens after macro
expansion, nesting, expression length, and the interface: 16 vertex input
locations, 16 varyings, 16 textures and 1 MiB of uniforms. These are WebGPU's default
limits. `x3d_shader_fuzz` ([gates](../build-and-tasks.md#sanitizer-and-fuzz-gates-bld-2)) feeds it
arbitrary text.

The [WebGPU](../examples/webgpu.md#author-shader-programs) and
[native wgpu](../examples/wgpu-host.md#author-shader-programs) renderers compile the result
with naga ([ADR-0134](../../explanation/decisions/0134-scene-glsl-through-naga.md)). C hosts reach it
through [`x3d_shader_translate`](../c-api/render-feed.md#translated-programs).

## PoC consumer dispatch (Phase 5)

The PoC consumer in `examples/poc_renderer/draw_items.cpp` demonstrates the four-program dispatch. Its `makeGlShaderValidator` in `examples/poc_renderer/shaders.cpp` compiles and links each candidate in the GL context, so a program that fails to compile is skipped for the next shader or the material (`examples/poc_renderer/tests/author_shader_gl_test.py`):

| Condition | Program | Shader files |
|---|---|---|
| `item.shaderProgram` set and valid | author | every part linked (`linkAuthorProgram`), cached by stage and source; every author field is uploaded |
| `topology != Triangles OR !hasNormals` | unlit | `unlit.vert` / `unlit.frag` |
| `model == Physical` | PBR | `lit.vert` / `pbr.frag` |
| `model == Phong` | Phong | `lit.vert` / `lit.frag` |

The author program links VERTEX, FRAGMENT and any GEOMETRY, TESS_CONTROL and
TESS_EVALUATION parts. Tessellation needs GL 4.0 or `ARB_tessellation_shader`;
without it a program with those parts is invalid. A program with a
TESS_EVALUATION part draws `GL_PATCHES` of the primitive's vertex count (3, 2
or 1). Texture fields bind by the uniform's declared type: `sampler2D` to a 2D
texture, `sampler3D` to the GL_TEXTURE_3D built for a §33 texture (with its
repeatS/T/R), and `samplerCube` to a GL_TEXTURE_CUBE_MAP converted on the GPU
from the PoC's six-layer cube (each GL face texel takes the Figure 34.1 face
texel its direction pierces), so `texture(samplerCube, d)` and the built-in
cube lookup agree. A texture field is sampled as stored, without sRGB decoding,
in every host. A GeneratedCubeMapTexture used only by a shader field is
rendered like one in a material, and its cube map is converted again each
frame. A texture of another kind than the sampler, or an unresolved one,
samples white.

`pbr.frag` implements a metallic-roughness analytic BRDF (Cook-Torrance NDF + Schlick Fresnel + Smith geometry, sRGB output), plus image-based light from X3D 4.1 EnvironmentLights (`shaders/env.glsl`, below).

## Lighting model (reference evaluator)

The Phong/PBR programs (GLSL and their cpu_raster CPU ports, `cpuraster/MaterialShader.hpp`) are the ADR-0027 reference evaluator. The shaders evaluate §17 lighting and §23 headlight behavior.

- Colour space (ADR-0027). PhysicalMaterial (`pbr.frag`) uses a linear workflow: colour textures are sRGB-decoded, factors are linear, output is sRGB-encoded. Material (`lit.frag`) and UnlitMaterial stay in display space: no decode, no encode (`uGammaOutput = 0`), so the same authored colour renders alike through Phong and Unlit, and X3D 3.x content keeps its look. The spec says nothing about colour space; this mirrors common X3D browser practice for PBR vs classic materials.
- Per-light `ambientIntensity` (§17.2.2.4). Each light contributes `ambientIntensity_i · diffuseColor · material.ambientIntensity` (PhysicalMaterial has no ambientIntensity, so the ambient surface is `diffColor`), gated by attenuation/spot like the light's other terms. `LightDesc.ambientIntensity` (extracted by `runtime/extract/LightSystem.cpp`) surfaces as `EyeLight::ambientIntensity`; the PoC uploads it as `uLightAmbient[]` (vocab `lightAmbientIntensity[]`). This keeps today's squared-diffuse ambient convention (an ADR-0027 open question, card RND-2) unchanged.
- Physical lighting (§12.4.6, §17.2.2.6). The direct BRDF uses squared perceptual roughness for GGX, a height-correlated Smith visibility, and Schlick Fresnel. The diffuse term uses the non-metal fraction and dielectric Fresnel. The specular term mixes dielectric and metal reflectance. The occlusion function scales the accumulated light before the shader adds emission. An emissive fragment with no lights shows its emission alone.
- `NavigationInfo.headlight` (§23.4.4). headlight TRUE (default) turns the camera-space headlight ON regardless of the scene's own lights; FALSE turns it OFF. Both consumers' `buildEyeLights()` add it whenever the flag is on (reserving a `kMaxLights` slot so it is never dropped), not only as a no-lights fallback. §23.4.4 pins the headlight exactly: intensity 1, color (1 1 1), `ambientIntensity` 0.0, direction (0 0 −1).

## IBL / EnvironmentLight

`SceneExtractor::environmentLights()` returns the world-resolved `EnvironmentLightDesc` values ([Textures](extract-textures.md#environmentlight-x3d-41)). Both example hosts shade them through the same formulas (`shaders/env.glsl`, `cpuraster/MaterialShader.hpp`):

| Term | Phong (`lit.frag`) | Physical (`pbr.frag`) |
|---|---|---|
| Ambient | `color × ambientIntensity × material.ambientIntensity × base` | `color × ambientIntensity × diffColor × ao` |
| Diffuse | `base × E(N) × color × intensity`, E sRGB-encoded (display space), not clamped at 1 | `diffColor × (1 − envBRDFApprox(0.04, roughness, N·V)) × E(N) × color × intensity × ao` |
| Specular | `specularColor × specularCube(R) × color × intensity` | `mix(specularCube(R), E(R), roughness) × envBRDFApprox(F0, roughness, N·V) × color × intensity × ao` |

`E(d)` evaluates the nine irradiance coefficients (`irradianceCoefficients`, irradiance / pi) in their frame (`irradianceDirection`: the environment frame, or the world axes for a generated diffuse cube); the specular cube is read in its frame (`environmentDirection`); `R` is the reflection vector; `envBRDFApprox` is Karis' analytic split-sum fit. The diffuse term leaves out the share the dielectric specular layer reflects, so a surface never outshines a uniform environment. The specular cube's base level is sampled (no prefiltered mip chain). The GL PoC takes up to two EnvironmentLights per draw, with specular cubes on units 21-22 (none in a four-stage context).

The vocabulary's `envDiffuse`, `envSpecular`, `envSH`, `envIntensity` and `envRotation` name these inputs for author shaders; `brdfLUT` is consumer-managed. The PoC does not bind them to author programs.

## Two-channel split

The shader seam is intentionally split into two concerns:

- Vocabulary header (`ShaderUniformVocabulary.hpp`) — standalone, no `RenderItem.hpp` include; pure constexpr data; include cost is zero.
- Binding plan (`ShaderBindingPlan.hpp`) — includes `RenderItem.hpp` for `ShaderProgramDesc`/`ShaderFieldBinding`; computes the plan at consumer introspection time, not per-frame.

This keeps the vocabulary includable in any header without dragging in the full extraction contract.

## Headless CPU GLSL emulation (out-of-SDK)

- `examples/cpu_raster/` is a dependency-free CPU rasterizer that consumes
  this seam headlessly (no GPU/GLFW).
- It carries CPU ports of `lit.frag`/`pbr.frag`/ `unlit.frag` (all three
  material models) written against a small `glsl::` value layer, and a
  GLSL-subset interpreter (`cpuraster/GlslInterpreter.hpp`) that *executes*
  the FRAGMENT stage of each item's `RenderItem::shaderProgram` with its
  author fields as uniforms (`cpuraster/AuthorShader.hpp`).
- Its `interpreterShaderValidator()` makes "the fragment stage compiles in the
  interpreter" the host's isValid check; the vertex stage is accepted but not
  run (the rasterizer supplies the varyings). The CPU host runs no GEOMETRY or
  tessellation stage, so a program with one is invalid there and the next
  shader draws.
- `texture()` (also `texture2D`, `textureCube`, `texture3D`) samples by the
  bound texture: a cube map at a vec3 direction, a 3D texture at a vec3
  (s, t, r), a 2D texture at a vec2. SFImage fields arrive as int arrays, and
  generated cube maps in shader fields are rendered like those in materials.
- `--frag` still forces one fragment shader onto every item.
- It binds the same `ShaderUniformVocabulary` names this seam defines, making
  the shader seam testable as a GPU-free golden-image harness
  (`examples/cpu_raster/tests/author_shader_test.cpp`); see `examples/cpu_raster/README.md`.

Runtime interpreter failures retain the material fallback. Each draw logs its
first `GlslError`, and the thread-local `interpreterRuntimeErrors` counter records
every failed fragment. Unexpected exceptions propagate to the host. The author
shader regression checks that ordinary rendering produces no runtime errors.

Its `cpuraster/Texture.hpp` sampler consumes the §18.4.9 state surfaced on
`TextureRef::extSampler` (see [Texture extraction](extract-textures.md)):
REPEAT, CLAMP, CLAMP_TO_EDGE, CLAMP_TO_BOUNDARY and MIRRORED_REPEAT wrap modes,
plus magnification/minification filters, generated box-filter mip levels and
footprint sampling with anisotropy up to 16. Each texture stage and material
slot uses its own mapped/generated/transformed coordinates. The CPU also applies
per-light triangle shadow queries and keeps direct intensity separate from ambient
emission; the OpenGL PoC retains the remaining limitations recorded in the ledger.

## Related

- [ADR-0021: Material + Shader Design](../../explanation/decisions/0021-material-shader-design.md)
- [Materials subsystem](materials.md)
- [Texture, material and light extraction](extract-textures.md)
- [Architecture](../../explanation/architecture.md)
