---
title: "ADR-0021: Material + Shader Design (discriminated union + vocab + introspection)"
summary: MaterialDesc carries an explicit lighting model, and author shader uniforms are matched against a published vocabulary.
tags: [adr, materials, shaders, pbr, phong, extract, discriminated-union]
updated: 2026-12-23
related:
  - 0077-x3d41-superset-bindings.md
  - ../architecture.md
  - ../../reference/subsystems/materials.md
  - ../../reference/subsystems/shaders.md
  - ../../reference/subsystems/extract-textures.md
  - 0015-extraction-pull-per-path.md
---

# ADR-0021: Material + Shader Design (discriminated union + vocab + introspection)

## Status

Accepted (2026-06-21). EnvironmentLight, left out at first because the 4.0 object
model lacks it, arrived with the 4.1 bindings
([ADR-0077](0077-x3d41-superset-bindings.md)).

## Context

The first `MaterialDesc` was one flat set of fields. A renderer had to guess the
lighting model from which fields were set, `Appearance.backMaterial` was lost, and
each renderer invented its own names for the values an author shader needs.

## Decision

| Question | Choice | Reason |
|---|---|---|
| Lighting model | `MaterialDesc::model` is `Phong`, `Physical` or `Unlit`; the `phong` and `physical` blocks are plain members, and only the active one is valid | A consumer branches once and reads scalars directly. `std::variant` would need a visitor at every read |
| Back material | `std::unique_ptr<MaterialDesc> backMaterial`, with `doubleSided` set when present | The type contains itself, so it needs a pointer. A back material of another model is reported and still extracted |
| Texture coordinates | `TextureRef::texCoordMapping` holds the slot's `*Mapping` name; empty means the first set | One string per texture, no separate structure |
| Metallic-roughness maps | One `MetallicRoughness` slot, channels as in glTF (green roughness, blue metallic) | A renderer must not fetch the same image once per channel |
| Uniform names | `ShaderUniformVocabulary.hpp`, a `constexpr` table with no other SDK include | Names can be added without breaking a consumer |
| Author shaders | `buildBindingPlan` sorts each declared uniform into three groups: known to the vocabulary, an author field, or unrecognized with a spelling suggestion | Values the SDK owns, values the author owns and mistakes need different handling |

## Consequences

**Positive:**

- A renderer picks its shading path from one field.
- The binding plan is computed once per shader, not per frame.

**Trade-offs / costs:**

- Every descriptor holds both blocks, one of them unused.
- `MaterialDesc` needs explicit copy operations because of the owned back
  material.

## Related

- [Architecture](../architecture.md)
- [Materials](../../reference/subsystems/materials.md)
- [Shaders](../../reference/subsystems/shaders.md)
- [Texture, material and light extraction](../../reference/subsystems/extract-textures.md)
- [ADR-0015: Extraction pull](0015-extraction-pull-per-path.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-21-material-shader-design.md)
