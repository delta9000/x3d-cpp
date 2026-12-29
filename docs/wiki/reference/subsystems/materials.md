---
title: Materials
summary: "The material data a renderer receives: Phong, physical and unlit materials, back materials, texture coordinate mapping and packed channels."
tags: [subsystem, materials, extract, appearance, pbr, phong]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - extract-textures.md
  - shaders.md
  - ../../explanation/decisions/0021-material-shader-design.md
---

# Materials

## Purpose

Converts an X3D `Appearance` node (and its child `material`, `backMaterial`, and texture nodes) into a renderer-facing `MaterialDesc` discriminated union.  The conversion is reflection-generic — it reads every field by X3D name through the generated reflection layer and adds no members to generated nodes.  The result is a plain-data descriptor a consumer can bind without touching the X3D node graph.

## Key files

| File | Role |
|---|---|
| `runtime/geometry/RenderItem.hpp` | Defines `MaterialDesc`, `PhongParams`, `PhysicalParams`, `TextureRef`, `MaterialModel`, `AlphaMode` and `ShaderFieldBinding` |
| `runtime/geometry/RenderItem.cpp` | Implements material copying, comparisons, alpha checks and colour conversion |
| `runtime/geometry/RenderItemShader.hpp` | Defines `ShaderProgramDesc` and `ShaderStageDesc` |
| `runtime/extract/MaterialSystem.hpp`, `runtime/extract/MaterialSystem.cpp` | `materialOf()` and `texturesOf()` read material properties and select texture slots for an `Appearance` |
| `runtime/geometry/X3DFieldValue.hpp` | `X3DFieldValue` discriminated union for typed author-shader field values |

## MaterialDesc layout

```
MaterialDesc {
  MaterialModel model;          // Phong | Physical | Unlit
  SFColor       emissive;
  float         normalScale;
  float         transparency;
  AlphaMode     alphaMode;      // Opaque | Mask | Blend | Auto
  float         alphaCutoff;
  bool          doubleSided;    // true with a backMaterial or a TwoSidedMaterial
  PhongParams   phong;          // valid when model == Phong
  PhysicalParams physical;      // valid when model == Physical
  vector<TextureRef> textures;
  unique_ptr<MaterialDesc> backMaterial;
  bool backMaterialConstraintMet;
  LinePropertiesDesc  line;     // §12.4.6 SEAM-LINEPOINT (applied/linetype/width)
  PointPropertiesDesc point;    // §12.4.8 SEAM-LINEPOINT (scale/attenuation/min/max)
  FillPropertiesDesc fill;      // §12.4.3 (filled/hatched/hatchColor/hatchStyle)
  SFColorRGBA toRGBA() const;   // composes RGB + alpha = 1 - transparency
  bool blended(bool vertexAlpha = false) const; // Blend, or Auto with alpha below 1
  bool alphaTexture() const;    // a colour texture can lower the alpha
}
```

`MaterialModel` selects the active variant:

| X3D node | MaterialModel | Primary color field |
|---|---|---|
| `Material` | `Phong` | `diffuseColor` |
| `PhysicalMaterial` | `Physical` | `baseColor` |
| `UnlitMaterial` | `Unlit` | `emissiveColor` |
| null material under present Appearance | `Unlit` | white (1,1,1) — spec §12.4.2 |
| null Appearance entirely | `Unlit` | white — debug always-draws fallback |

## materialOf dispatch

`materialOf()` in `runtime/extract/MaterialSystem.cpp` selects the descriptor model by the type name of `Appearance.material` and reads its fields through reflection.

Fields covered per model:

Phong (Material): `diffuseColor`, `emissiveColor`, `specularColor`, `shininess`, `ambientIntensity`, `occlusionStrength`, `normalScale`.

Physical (PhysicalMaterial): `baseColor`, `metallic`, `roughness`, `occlusionStrength`, `emissiveColor`, `normalScale`.

Unlit (UnlitMaterial): `emissiveColor`, `transparency`, `normalScale`.

`alphaMode` and `alphaCutoff` are always read from `Appearance` regardless of material type, and a back material carries the same two values.

| `AlphaMode` (§12.4.2) | What a consumer does with the fragment's alpha |
|---|---|
| `Opaque` | Ignores it: the surface is drawn opaque whatever `transparency` and the textures say. |
| `Mask` | Discards the fragment below `alphaCutoff` and draws the rest opaque. |
| `Blend` | Blends the fragment over what is behind it in proportion to alpha. |
| `Auto` (the X3D default) | [Chooses](#auto-alpha) between blending and drawing opaque. |

### Auto alpha

`MaterialDesc::blended(vertexAlpha)` gives the choice that both example renderers and the glTF writer
make: blend when the final alpha can be below 1, opaque otherwise. It can be when one of these holds:

- `transparency` is above 0;
- the vertex colours are RGBA (`MeshData::colorsHaveAlpha`, passed by the caller);
- `alphaTexture()`: the Appearance texture, `diffuseTexture`, `baseTexture` or an UnlitMaterial's
  `emissiveTexture` has an alpha channel and a pixel alpha below 255. The channel counts with 2 or 4
  components, or when the decoder left `TexturePixels::components` 0 (§18.2.2).

| Texture | Counts as |
|---|---|
| An RGBA image that is 255 throughout | Opaque |
| A MultiTexture stage with an alpha channel | Translucent, since its mode can lower the alpha |
| An alpha channel under CLAMP_TO_BOUNDARY with a translucent border | Translucent |
| A URL texture not yet decoded | Opaque |

The alpha is `1 - transparency` times the alpha of the mixed texture. Per-vertex colours replace it only when `MeshData::colorsHaveAlpha` is set: a ColorRGBA node (and particle and splat colours) carries its own alpha, while a Color node replaces the colour and keeps the material's alpha (§17.2.2.3); the fourth component of `MeshData::colors` is then a filler 1.

## Polygon fill and hatching

`materialOf` reads all four `Appearance.fillProperties` fields into
`MaterialDesc::fill`. An absent node means ordinary filling without hatching;
a present node defaults to both filling and hatching. Field edits and replacing
the node refresh the descriptor through `RenderDelta::updatedMaterial`.

- The CPU and OpenGL reference consumers apply fill properties only to
  polygons.
- They implement the six required patterns (horizontal, vertical, positive and
  negative diagonals, and the two crosshatches); unsupported styles use
  horizontal lines.
- Hatching overlays `hatchColor` on the shaded material.
- Disabling filling leaves holes between hatch lines, with no color or depth
  writes in those holes.
- Disabling both flags removes polygon fragments while leaving lines and
  points unaffected.

The reference consumers use an eight-pixel window-space grid with one-pixel
lines. Hatch fragments retain material alpha and alpha-test coverage, and fog
is applied to the hatch color. Grid spacing and this opacity treatment are
consumer choices; §12.4.3 specifies the patterns, color and fill-before-hatch
ordering without defining a separate hatch opacity.

## backMaterial — two-sided surfaces

When `Appearance.backMaterial` is present:

1. The field is read the same way as the front material — same three-way dispatch, same field reads.
2. The validator and runtime check for the same one-sided class, texture node references and mapping values (§12.2.3). A valid pair shares the effective textures, including the `Appearance.texture` fallback. The runtime exposes the result through `backMaterialConstraintMet`.
3. `MaterialDesc::doubleSided` is set `true`.
4. The back descriptor is stored as `unique_ptr<MaterialDesc> backMaterial` (avoids the self-referential incomplete-type problem of `optional<MaterialDesc>`).

A `TwoSidedMaterial` (§12.4.7) without an `Appearance.backMaterial` decodes as Phong from its front fields and sets `doubleSided`. With `separateBackColor` TRUE it also fills `backMaterial` as a Phong descriptor from `backAmbientIntensity`, `backDiffuseColor`, `backEmissiveColor`, `backShininess`, `backSpecularColor` and `backTransparency`, sharing the front textures, so `backMaterialConstraintMet` is true. With `separateBackColor` FALSE there is no back descriptor and the front fields colour both sides. The validator rejects an explicit `Appearance.backMaterial` with `TwoSidedMaterial`.

The CPU consumer selects a valid back descriptor for back-facing fragments and uses the front material on both sides for an invalid pair. The OpenGL
PoC still uses the front material on both faces; its two-sided normal handling
does not implement a distinct back material. Appearance fill properties apply
to both faces in either consumer.

## Texture extraction and multi-UV

`texturesOf(appearance)` collects `TextureRef` entries from the material's texture fields and `Appearance.texture` (§12.2.5):

- Every populated material texture field becomes a ref in its slot.
- `Appearance.texture` is surfaced as `Slot::BaseColor` whenever the texture the lighting equations mix into the colour is NULL: `Material.diffuseTexture`, `PhysicalMaterial.baseTexture` or `UnlitMaterial.emissiveTexture`. The material's other textures (emissive, specular, normal, occlusion and so on) do not displace it.
- `MultiTexture` in any slot expands to one `TextureRef` per channel, each initially carrying its stage index in `channel`, `multiStage` set, and the stage's `multiMode`, `multiSource`, `multiFunction`, `multiColor` and `multiAlpha` (other refs keep their defaults with `multiStage` false). Enrichment resolves named mapping labels to geometry UV channels while retaining authored stage order.

Each `TextureRef` carries `texCoordMapping` (the X3D v4 `xxxTextureMapping` field value, empty = UV set 0).  `mappingOf(materialNode, textureFieldName)` reads the mapping by constructing `fieldName + "Mapping"` and using the reflection layer — no generated-node dependency.

The CPU consumes these mappings for every material slot, including ambient and
shininess textures. Ambient texture RGB modulates ambient colour; shininess texture
alpha modulates the specular exponent; `Material.occlusionTexture` red scales the
summed light contributions, not the emissive term, by `occlusionStrength`
(§17.2.2.3). Material-free Appearance textures render
through the unlit Emissive slot. See [Texture extraction](extract-textures.md)
for coordinate generators and MultiTexture operators.

## ORM channel-packing and the AO source

`Slot::MetallicRoughness` maps to the X3D `PhysicalMaterial.metallicRoughnessTexture` (or an ORM combined image).  The channel assignment follows glTF §3.9.4 / X3D §17:

| Channel | Semantic |
|---|---|
| R | Occlusion (only when the image is explicitly ORM-packed — see below) |
| G | Roughness |
| B | Metallic |

The SDK emits exactly one `MetallicRoughness` `TextureRef` per packed map.  Consumers must not request separate Metallic / Roughness / Occlusion textures from the same image.  The color-space convention for each slot is documented in the `TextureRef::Slot` enum comment in `runtime/geometry/RenderItem.hpp`.

Ambient-occlusion source (§12.4.6):  `PhysicalMaterial.occlusionTexture` (red channel), scaled by `occlusionStrength`, is the occlusion source — it is surfaced as a separate `Slot::Occlusion` ref.  A consumer must not derive AO from the metallic-roughness texture's R channel: the extractor emits no "ORM-packed" marker, so `Slot::MetallicRoughness` is treated as roughness (G) + metallic (B) only.  The CPU reference evaluator (`examples/cpu_raster/cpuraster/MaterialShader.hpp`) and the PoC GLSL (`examples/poc_renderer/shaders/pbr.frag`) apply AO from `Slot::Occlusion` alone.

## toRGBA and gamma stance

`MaterialDesc::toRGBA()` produces `SFColorRGBA{ rgb, 1.0 - transparency }` where `rgb` is `phong.diffuse`, `physical.baseColor`, or `emissive` depending on model.

Gamma / sRGB stance: the SDK emits colors in the space they were authored.  X3D uses linear-intensity floats for Material/PhysicalMaterial.  The PoC consumer in `examples/poc_renderer/` treats `BaseColor` and `Emissive` texture slots as sRGB (uses `GL_SRGB8_ALPHA8`), treats Normal/Occlusion/MetallicRoughness as linear, and applies `linearToSRGB()` gamma-correction at fragment output.  The SDK itself does not apply gamma; that is consumer policy.

## Seam boundary

`materialOf` and `texturesOf` are pure extraction functions — they consume `const X3DNode*` and return POD descriptors.  No renderer state, no OpenGL, no GLFW, no DynamicFieldStore.  The consumer drives the render loop; the SDK drives the descriptor.

## Related

- [ADR-0021: Material + Shader Design](../../explanation/decisions/0021-material-shader-design.md)
- [Texture, material and light extraction](extract-textures.md)
- [Shaders subsystem](shaders.md)
- [Architecture](../../explanation/architecture.md)
