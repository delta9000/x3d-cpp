---
title: "ADR-0028: Shadow Visibility Seam"
summary: The standard fixes how a shadow darkens a light but not how occlusion is found, so the two are separate; the planned ShadowQuery callback was not built.
tags: [adr, seam, shadows, lighting, conformance, thesis, proposed]
updated: 2026-12-23
related:
  - 0113-reference-shadow-maps.md
  - 0027-reference-lighting-evaluator.md
  - ../architecture.md
  - ../../reference/subsystems/extract.md
  - 0021-material-shader-design.md
  - 0026-audiobackend-second-backend-swap-test.md
---

# ADR-0028: Shadow Visibility Seam

## Status

Superseded in part by [ADR-0113](0113-reference-shadow-maps.md). The split between
darkening and occlusion stands, and so does `RenderItem.castShadow`. The proposed
`ShadowQuery` callback with a ray-casting default was never built: renderers find
occlusion themselves, and the reference renderer uses shadow maps.

## Context

§17 of ISO/IEC 19775-1 covers one half of shadows:

- **Darkening is exact.** When a light's `shadows` is TRUE and a caster blocks it,
  its contribution is scaled by `1 - shadowIntensity`.
- **Finding the blocker is open.** Implementations "are allowed some variations in
  shadow rendering", and only geometry with `castShadow` TRUE counts.

## Decision

- The lighting evaluator ([ADR-0027](0027-reference-lighting-evaluator.md)) takes
  a per-light visibility from 0 to 1 and applies the scaling.
- Extraction reports `castShadow` on every `RenderItem`.
- Occlusion belongs to the renderer. Tests check properties any technique must
  have, not values: no darkening with `shadows` FALSE, a blocked point is darker,
  a shape with `castShadow` FALSE blocks nothing, and a lit convex surface does
  not shadow itself.

## Alternatives rejected

- **One prescribed algorithm.** The standard gives no result to match.
- **Occlusion computed at extraction.** It changes with every moving light or
  shape and depends on the technique.

## Related

- [Architecture](../architecture.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [ADR-0021: Material and shader design](0021-material-shader-design.md)
- [ADR-0026: AudioBackend swap test](0026-audiobackend-second-backend-swap-test.md): testing by invariants
