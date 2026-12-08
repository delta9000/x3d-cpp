---
title: "ADR-0027: Reference Lighting Evaluator"
summary: "X3D §17 pins a normative lighting equation (per-light contribution, ambient/diffuse/specular terms, attenuation, spot factor, scope, the shadowTest modulation, fog), so the shading math has a reference result. The CPU rasterizer is the reference renderer: it evaluates those equations as written, owns the conventions the clause leaves open (colour space, saturation), and is checked per pixel by the pixel models. PhysicalMaterial shades in linear space, Material and UnlitMaterial in display space."
tags: [adr, lighting, materials, rendering, conformance, thesis, accepted]
updated: 2026-12-08
related:
  - ../architecture.md
  - 0021-material-shader-design.md
  - 0028-shadow-visibility-seam.md
  - ../../reference/subsystems/materials.md
  - ../../reference/spec-models.md
  - ../../reference/examples/cpu-raster.md
---

# ADR-0027: Reference Lighting Evaluator

## Status

**Accepted** (2026-09-26; proposed 2026-06-26). On acceptance the colour-space
convention was refined from "linear everywhere" to the rule below. Amended
2026-12-08: the CPU rasterizer is the reference renderer, the specular term,
light scope and attenuation distance follow the clause as written, and the
pixel models are the proof by value that decision 3 calls for. No SDK render
API ships with this ADR.

## Context

ADR-0021 settled how a material is *described* (`MaterialDesc`: Phong / Physical /
Unlit, `ShaderUniformVocabulary`, `buildBindingPlan()`). It deliberately stopped
at the descriptor and left *evaluation* — turning a `MaterialDesc` + lights into a
pixel color — to the consumer. Two facts make that boundary need its own decision:

- **The shading math has a normative result.** X3D §17 (ISO/IEC 19775-1) pins the
  lighting equation: per-light ambient/diffuse/specular contributions, the
  attenuation and spotlight terms, and the `shadowTestᵢ` modulation
  (`shadows ? (occluded ? 1−shadowIntensity : 1) : 1`). This is the opposite of
  shadow *generation*, which the same spec leaves implementation-defined — the
  distinction ADR-0028 turns on. Because §17 pins a *result*, a *reference*
  evaluator can legitimately exist (ADR-0028 calls this "ADR-0027's premise").

- **The conventions around that math are currently unpinned and divergent.** The
  reference consumers' `MaterialShader.hpp` (and the matching GLSL) carry several
  decisions that no ADR records and that disagree with each other:
    - Phong **ambient squares diffuse** rather than being linear in it.
    - Authored colors are **not sRGB-decoded**, while only the *lit* paths
    re-encode — so the same authored `0.8` renders differently through
    `UnlitMaterial` vs `Material`.
    - The per-light **`shadowTest` is hardcoded to `1`** (the "no shadow backend
    wired" stand-in ADR-0028 describes), with no single place that owns applying
    it once ADR-0028's `ShadowQuery` seam lands.

  These are the substance of the rendering findings in the GitHub Project
  (color-space / ambient ADR; lighting/texture-model divergences) — symptoms of a
  missing owner, not independent bugs.

## Decision

**1. There is one reference lighting evaluator, in the CPU rasterizer.** The §17
lighting equation is evaluated in a single place — conceptually
`shade*(MaterialDesc, surface, lights, …) -> color` — and that place is the
*reference result* for the spec-normative shading path. The SDK still ships
descriptors, not a renderer; the evaluator is `examples/cpu_raster`'s
`MaterialShader`, and `x3d_cpu_raster` is the reference renderer: where the
standard gives an equation for a pixel, it evaluates that equation as written.
Any other renderer is judged by the same per-pixel checks; the GL PoC passes
the lighting model as CTest `x3d_poc_spec_pixels_gl` and the texturing model
as `x3d_poc_spec_texture_pixels_gl`.

**2. The evaluator owns the unpinned conventions.** The following are decisions of
this evaluator, pinned once, not per-consumer:

- **Color space: linear when PhysicalMaterial.** ISO 19775-1's lighting
  clause says nothing about colour space, so this is chosen to balance spec
  fidelity and appearance. PhysicalMaterial, glTF's material model, uses the
  glTF linear workflow: factors are linear, colour textures are sRGB-decoded,
  lighting is linear and the output is sRGB-encoded. Material (Phong) and
  UnlitMaterial stay in display space, with no decode and no encode, so X3D
  3.x content keeps the look it was authored for and the same authored
  colour renders alike through Phong and Unlit. This matches common X3D
  browser practice (e.g. Castle Game Engine's default).
- **Ambient term.** Linear in diffuse, exactly as §17 writes it:
  `ambient_i = light.ambientIntensity × material.ambientIntensity ×
  diffuseParameter`, not squared.
- **Shadow modulation.** The evaluator takes a per-light `visibility ∈ [0,1]`
  (and `shadowIntensity`) and applies `shadowTestᵢ` exactly per §17. This is
  the API surface ADR-0028's `ShadowQuery` seam feeds; the current hardcoded
  `1` becomes the documented "no shadow backend wired" default.
- **Specular term.** As §17.2.2.5 writes it:
  `specular_i = intensity × specularParameter × (N·H)^(shininess × 128)`, with
  no N·L factor and no floor on the power. The OpenGL equations the clause
  cites drop the term where N·L is 0; the clause's own equation does not.
  Shininess 0 is the power 0. Where the base is also 0 the equation has no
  value, and the evaluator uses 1.
- **Light scope.** `on_i` includes §17.2.1.2 scope: the evaluator lights a
  placement only with the lights that reach it
  (`SceneExtractor::lightsOf`, `lightApplies`).
- **Attenuation distance.** §17.2.2.3 measures it in the light's coordinate
  system. The extraction resolves `LightDesc.attenuation` and `radius` to world
  units by the light's ancestor scale, so the evaluator uses world distances
  with both.
- **Range.** A colour component above 1 is written as 1; the equations state no
  clamp.

**3. Conformance is proven by value where the spec pins a value.** Unlike the
shadow-*visibility* seam (ADR-0028, proven on structural invariants because the
spec gives no normative result), the lighting equation is checked against
expected colours: the [pixel models](../../reference/spec-models.md#pixel-models)
predict the colour of sampled pixels of generated scenes from the clause
equations, written without reading the evaluator, and compare them with the
image the renderer writes. Each prediction names its clause rule; a choice the
clause leaves to a reading is a rule of kind `reading`, and a pixel the clause
gives no single colour is not compared. The gate is CTest
`x3d_cpuraster_spec_pixels`.

## Scope / non-goals

- **Not a renderer.** No GPU pipeline, no SDK render API — this records *which*
  math is normative and *who* owns the conventions, so the reference consumers and
  any third-party consumer agree on results.
- **Shadow generation is out of scope** — that is ADR-0028's seam. This ADR owns
  only the *modulation input* to the equation.
- **IBL / EnvironmentLight remain deferred** (ADR-0021): the reserved
  `envDiffuse`/`envSpecular`/`envSH`/`brdfLUT` vocabulary entries are not part of
  the normative §17 path.

## Consequences

- **+** Gives ADR-0028 the evaluator it references — the dangling dependency is
  resolved, and the shadow modulation has a defined home.
- **+** Turns the color-space, ambient, and lighting-model divergences from
  scattered per-consumer accidents into one pinned, testable convention.
- **+** Restores a contiguous ADR sequence (0026 → 0027 → 0028) for the coverage
  manifest.
- **−** Promotes reference-consumer code to a conformance surface, so changing the
  shading math now requires updating the pixel models and this ADR.
- **−** The reference renderer departs from fixed-function OpenGL where the
  clause does: a specular highlight can appear from a light just behind a
  surface, and a `shininess` of 0 gives the full specular colour.
- **−** What the pixel models do not generate (textures, PhysicalMaterial,
  transparency, shadows, curved surfaces) is still unproven by value.
- **−** Pinning sRGB/linear and the ambient term will shift reference-render golden
  values when implemented (a deliberate, gated change, not free).

## Alternatives considered

1. **Leave evaluation entirely to consumers (status quo).** Rejected: ADR-0028
   needs a named owner for the normative modulation, and the unpinned conventions
   keep producing the divergences tracked in the Project.
2. **Fold these conventions into ADR-0021.** Rejected: ADR-0021 is explicitly the
   *descriptor* decision and stops at the seam; evaluation and its normative result
   are a distinct concern that ADR-0028 already cites by its own number.
3. **A full SDK rendering API.** Rejected: out of the headless, renderer-agnostic
   scope — the SDK ships descriptors; the evaluator is the reference *consumer's*
   shared core, not a product API.

## Related

- [Architecture](../architecture.md)
- [ADR-0021: Material + Shader Design (discriminated union + vocab + introspection)](0021-material-shader-design.md)
- [ADR-0028: Shadow Visibility Seam](0028-shadow-visibility-seam.md)
- [Materials (§12 Shape + Appearance)](../../reference/subsystems/materials.md)
