---
title: "ADR-0091: Particles simulated in the runtime, drawn by the renderer"
summary: ParticleSystemSim steps every ParticleSystem after the cascade; renderers read live particles per RenderItem, and picking, collision and bounds use the same particles.
tags: [adr, particle-systems, extract, picking]
updated: 2026-12-03
related:
  - ../../reference/subsystems/particles.md
  - ../../reference/subsystems/extract.md
  - ../../reference/subsystems/system-pointing.md
---

# ADR-0091: Particles simulated in the runtime, drawn by the renderer

## Status

Accepted

## Context

§40 particles are born, moved and aged every frame, and §40.2.5 makes QUAD,
TRIANGLE and GEOMETRY particles count for pointer picking, pick sensors and
collision. A renderer needs the particles but should not have to simulate
them, and the SDK does not draw. Particle counts change every tick, so
publishing them as ordinary geometry would re-emit a RenderItem and rebuild a
mesh per tick.

## Decision

- `ParticleSystemSim` (attached by `attachStandardRuntime`) owns the
  simulation and steps it in a post-cascade hook, after field changes apply
  (§40.2.5), with its own seeded generator per system.
- A ParticleSystem is one stable RenderItem carrying `ParticleDesc`. The live
  particles are pulled by render id: `particleFrame` (raw arrays) or
  `particleMesh` (expanded for the `geometryType`, with the camera's axes for
  SPRITE).
- Picking, pick sensors, viewer collision and bounds read the same particles
  through source callbacks the simulation installs on the context, so the
  scene-side systems do not depend on the simulation's type.
- Particles live in the ParticleSystem's local frame.

## Consequences

- A renderer that ignores `RenderItem::particles` draws nothing for a
  ParticleSystem; one that reads it needs no particle code beyond drawing a
  mesh.
- Pick sensors evaluate during the cascade and so see the previous tick's
  particles.
- Bounds of a ParticleSystem change every tick it has particles, which bumps
  the bounds revision and refits the pick index's boxes.
