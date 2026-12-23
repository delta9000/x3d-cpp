---
title: "ADR-0027: Reference Lighting Evaluator"
summary: The CPU rasterizer evaluates the lighting equations as the standard writes them, and other renderers are judged against the same per-pixel checks.
tags: [adr, lighting, materials, rendering, conformance, thesis, accepted]
updated: 2026-12-23
related:
  - 0021-material-shader-design.md
  - 0113-reference-shadow-maps.md
  - ../../reference/spec-models/pixels.md
  - ../architecture.md
  - ../../reference/subsystems/materials.md
  - 0028-shadow-visibility-seam.md
---

# ADR-0027: Reference Lighting Evaluator

## Status

Accepted (2026-09-26). Amended 2026-12-08: the CPU rasterizer became the reference
renderer, checked by the pixel models.

## Context

The SDK describes materials ([ADR-0021](0021-material-shader-design.md)) and leaves
shading to the renderer. §17 of ISO/IEC 19775-1 gives exact lighting equations,
yet the example renderers disagreed: one squared the diffuse colour in the ambient
term, and the same authored colour came out differently through `Material` and
`UnlitMaterial`. No document said which was right.

## Decision

**One reference evaluator.** `examples/cpu_raster` evaluates each equation as
written. The SDK still ships descriptors and no rendering API.

**Conventions it fixes:**

| Topic | Rule |
|---|---|
| Colour space | The clause gives none. `PhysicalMaterial` uses the glTF linear workflow: decode colour textures, light in linear space, encode the result. `Material` and `UnlitMaterial` stay in display space, so older content keeps its look |
| Ambient | `light.ambientIntensity × material.ambientIntensity × diffuse`, linear in diffuse |
| Specular | `intensity × specular × (N·H)^(shininess × 128)`, with no N·L factor and no lower limit on the power. Where power and base are both 0, the result is 1 |
| Shadows | A per-light visibility scales the term by `shadowIntensity`. [ADR-0113](0113-reference-shadow-maps.md) supplies it |
| Light scope | A placement is lit only by the lights that reach it (`SceneExtractor::lightsOf`) |
| Attenuation | Measured in the light's coordinate system. Extraction converts it to world units |
| Range | Components above 1 are written as 1 |

**Checked by value.** The [pixel models](../../reference/spec-models/pixels.md)
predict pixel colours from the clause text and compare them with the image. A
choice the clause leaves open is recorded as a reading. The gate for the reference
is CTest `x3d_cpuraster_spec_pixels`.

## Consequences

**Positive:**

- Any renderer can be tested against the same predictions.
- A lighting convention is written down once and changed deliberately.

**Trade-offs / costs:**

- The reference differs from fixed-function OpenGL where the clause does. A
  highlight can appear from a light just behind a surface.
- Changing the shading means updating the pixel models and this record.

## Alternatives rejected

- **Leave shading to each renderer.** That is how the disagreements arose.
- **Put the evaluator in the SDK.** The runtime stays free of rendering.

## Related

- [Architecture](../architecture.md)
- [Materials](../../reference/subsystems/materials.md)
- [ADR-0028: Shadow visibility](0028-shadow-visibility-seam.md)
