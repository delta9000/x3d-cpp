---
title: "ADR-0043: USD Material Port — UsdPreviewSurface Ceiling & Portable-GLSL Seam"
summary: USD materials import at UsdPreviewSurface level, and one portable fragment shader renders what X3D materials cannot express.
tags: [adr, asset-import, materials, shaders, usd, glsl, seam]
updated: 2026-12-23
related:
  - 0078-mesh-import-in-the-sdk.md
  - ../../reference/subsystems/asset-import.md
  - ../../reference/subsystems/materials.md
  - ../../reference/subsystems/shaders.md
  - 0021-material-shader-design.md
  - 0042-authoring-target.md
---

# ADR-0043: USD Material Port — UsdPreviewSurface Ceiling & Portable-GLSL Seam

## Status

Accepted. [ADR-0078](0078-mesh-import-in-the-sdk.md) moved the shader and its
generator into the SDK.

## Context

Four limits decide how much of a USD material survives an import:

| Limit | Effect |
|---|---|
| Reader | tinyusdz resolves `UsdPreviewSurface` only. MaterialX and other shader networks fail |
| Import scene | It dropped values the reader supplied, such as clearcoat and index of refraction |
| Shading | UsdPreviewSurface prescribes no equations. Pixar's Storm renderer is the accepted reference and is close to glTF |
| X3D | `PhysicalMaterial` has no index of refraction, clearcoat, specular workflow or opacity mode |

## Decision

- **UsdPreviewSurface is the most that is imported.** Other networks are skipped.
  Translating MaterialX graphs by hand is not practical, and vendoring its
  generator is a large dependency.
- **The import scene keeps every UsdPreviewSurface value** the reader supplies.
- **One reference shader**, `runtime/import/shaders/usd_preview_surface.frag`,
  implements the Storm equations. The same text runs in desktop OpenGL and in the
  CPU rasterizer's GLSL interpreter, so it avoids what the interpreter lacks.
- **`x3d import --emit-glsl`** writes one shader per material with the values baked
  in as constants. It is the only way to keep what `PhysicalMaterial` cannot hold.

## Consequences

**Positive:**

- The import has two stated levels: glTF metallic-roughness through X3D, full
  UsdPreviewSurface through the generated shader.
- With default values the shader agrees with the built-in physical shading to
  within 1/255 on average.

**Trade-offs / costs:**

- Materials built from MaterialX or general shader graphs are not imported.
- Roughness and metallic maps from two different images share one slot, as in X3D.
- A renderer that uses the shader must set every uniform. An unset index of
  refraction reads as 0 and turns the surface into a mirror.

## Related

- [Mesh import](../../reference/subsystems/asset-import.md)
- [Materials](../../reference/subsystems/materials.md)
- [Shaders](../../reference/subsystems/shaders.md)
- [ADR-0021: Material and shader design](0021-material-shader-design.md)
- [ADR-0042: Authoring target](0042-authoring-target.md)
