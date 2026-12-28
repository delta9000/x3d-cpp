---
title: Particle systems
summary: How X3D §40 ParticleSystem nodes are simulated each tick and how renderers read the live particles.
tags: [subsystem, events, extract, particle-systems]
updated: 2026-12-23
related:
  - extract.md
  - event-cascade.md
  - system-pointing.md
  - gltf-export.md
  - ../examples/cpu-raster.md
  - ../examples/poc-renderer.md
---

# Particle systems

## Purpose

X3D §40 describes particles that are born from an emitter, pushed by physics
models, coloured and textured by age, and drawn as points, lines, quads,
sprites or copies of a geometry. `ParticleSystemSim` runs that simulation for
every ParticleSystem in the scene after each tick's event cascade. The SDK does
not draw particles: each ParticleSystem is a RenderItem, and the renderer reads
its live particles either as raw per-particle arrays (`ParticleFrame`) or
expanded into an ordinary mesh (`particleMesh`).

## Key files

| File | Role |
|---|---|
| `runtime/events/ParticleSystemSim.hpp`, `runtime/events/ParticleSystemSim.cpp` | The simulation (`ParticleSystemSim`) and `installParticleSystems` |
| `runtime/events/TriangleSegmentIndex.hpp`, `runtime/events/TriangleSegmentIndex.cpp` | The bounding-volume tree that finds the boundary triangle a particle crosses |
| `runtime/geometry/Particles.hpp`, `runtime/geometry/Particles.cpp` | `ParticleGeometry`, `ParticleDesc`, `ParticleFrame`, `ParticleView`, `particleMesh` |
| `runtime/events/X3DSceneBridge.cpp` | `attachParticleSystems`, called by `attachStandardRuntime` |
| `runtime/extract/SceneExtractor.cpp` | Emits one `RenderItem` per ParticleSystem placement and implements `SceneExtractor::particleFrame` and `SceneExtractor::particleMesh` |
| `runtime/extract/RenderPlacement.hpp` | `RenderItem::particles` holds the placement's `ParticleDesc` |
| `runtime/scene/PickSystem.cpp` | Pointer picking and viewer collision against the live particle mesh (`setParticleSource`) |
| `runtime/events/PickSensorSystem.cpp` | Pick sensor targets that hold a ParticleSystem |
| `runtime/scene/BoundsSystem.hpp` | Bounds of the live particles (`setParticleSource`) |
| `examples/cpu_raster/cpuraster/SceneRender.hpp`, `examples/poc_renderer/draw_items.cpp` | Drawing the expanded mesh each frame |

## Simulation

`attachStandardRuntime` attaches every ParticleSystem and installs a
post-cascade hook. The hook advances each system to `ctx.now()` and then
processes the cascade again, so `isActive` changes reach routes in the same
tick (§40.2.5: field changes apply first, then particles are generated, moved
and drawn). Steps longer than 1/60 s are split into sub-steps of at most 1/60 s
(600 at most per tick). Each system has its own random generator seeded from
`ParticleSystemSim`'s seed, so a run is reproducible.

| ParticleSystem field | Behaviour |
|---|---|
| `enabled` | FALSE removes every particle; TRUE again restarts the system (ExplosionEmitter fires again), also when both are written between two ticks |
| `isActive` | TRUE while enabled with an emitter. A one-shot explosion becomes inactive when its last particle expires unless creation is suspended. |
| `createParticles` | FALSE stops births; live particles keep ageing and moving |
| `maxParticles` | Never more alive; when the cap shrinks, the oldest go first. Values above 2^20 (`kMaxParticlesPerSystem`) act as 2^20, and all systems of a scene together hold at most 2^22 (`kMaxParticlesPerScene`): past that a system emits only as others' particles die |
| `particleLifetime`, `lifetimeVariation` | A particle's lifetime is `particleLifetime · (1 + lifetimeVariation · U(−1, 1))`; it dies when its age reaches it |
| `particleSize` | Read at birth into `ParticleFrame::sizes` |
| `color`, `colorKey` | Color or ColorRGBA keyed by [particle age](#simulation), interpolated in HSV (alpha linearly), held after the last key |
| `texCoord`, `texCoordKey` | TextureCoordinate keyed by [particle age](#simulation), stepping at each key: four coordinates per key for QUAD and TRIANGLE, two for LINE |
| `emitter` | Births (below); NULL emits nothing |
| `physics` | Every enabled model, each sub-step; several models of one type add up |
| `geometryType`, `geometry` | How the renderer expands particles (`particleMesh`); `geometry` is the template for GEOMETRY |

Emitters other than ExplosionEmitter emit `maxParticles / particleLifetime`
particles per second, with the fraction carried to the next step. Births are
spread over the step, and a particle that dies within the step makes room for
the next. Each particle starts at the sampled emitter position
and integrates physics from its birth time to the frame time. An emitter
whose `on` is FALSE emits nothing.

| Emitter | Birth position and direction |
|---|---|
| PointEmitter | `position`; `direction`, or a uniformly random direction when it is zero |
| ConeEmitter | `position`; uniform over the solid angle within `angle` of `direction` |
| ExplosionEmitter | `position`, uniformly random directions; `maxParticles` at once, once until the system restarts or gets another emitter |
| PolylineEmitter | A uniformly random point on the polyline of `coord` and `coordIndex` (the points in order without an index; the origin without coordinates); `direction`, random when zero |
| SurfaceEmitter | An area-weighted random point on `surface`, moving along the interpolated normal; a surface that is not `solid` emits from a random side |
| VolumeEmitter | A random point on the closed mesh of `coord` and `coordIndex`; `direction` (random when zero), reflected to point inward when `internal` is TRUE and outward when FALSE |

Every emitter's `speed`, `mass` and `surfaceArea` are scaled per particle by
`1 + variation · U(−1, 1)`.

| Physics model | Effect each sub-step |
|---|---|
| ForcePhysicsModel | Acceleration `force / mass` |
| WindPhysicsModel | Gust speed `speed · (1 + gustiness · U(−1, 1))` once per step; pressure `0.64615 · speed²` times the particle's `surfaceArea`, divided by `mass`; direction per particle is `direction` plus a random unit vector scaled by `turbulence`; one step adds at most twice the gust speed, and the velocity component along the wind is capped at the gust speed |
| BoundedPhysicsModel | Particles reflect off the triangles of `geometry` |

Massless particles (`mass` 0) feel neither force nor wind. VolumeEmitter keeps
`internal` particles inside its volume by the same reflection.

Reflection takes the nearest surface of all the boundaries first and goes on
with the rest of the step, up to eight times in one sub-step; a particle that
has bounced eight times waits at the last surface for the next sub-step. A
particle reflects from slightly before a surface (1e-5 m, or more far from the
origin and for a long step), so rounding never puts it on the other side.

For a Box boundary, the simulation skips triangle tests when both endpoints
of a step lie inside the box by that margin. Very large boxes, where the
intersection calculation could overflow, and all other boundary geometries
always use the triangle mesh.

A particle's step is tested only against the boundary triangles whose bounds
it meets (`TriangleSegmentIndex`, built once per boundary mesh and again when
its geometry, or a node that geometry reads, is edited), so a detailed volume costs about as much per particle
as a simple one. Of two triangles hit at the same point, the earlier in the
mesh decides the reflection. Edits to other geometry in the scene leave the
emitter, boundary and template meshes in place.

After a pause longer than any particle lives, only the last lifetime is
simulated: nothing older could still be alive. Steps are at most 1/60 s long,
except that one tick does at most 2^22 particle steps per system (and 600 steps
in all): a million particles catch up in 4 longer steps. A particle whose position or
velocity leaves float range is removed.

| Choice §40 leaves open | Behaviour |
|---|---|
| Frame | Particles live in the ParticleSystem's local frame and move with it |
| Emission rate | `maxParticles / particleLifetime` per second |
| What `variation` scales | `speed`, `mass` and `surfaceArea` |
| Wind pressure | `10^(2 log10 speed) · 0.64615` |
| Ramp keys (`colorKey`, `texCoordKey`) | Particle age in seconds; in a file that declares X3D 4.1 or later, the fraction of the particle's lifetime that has passed (4.1 §40.4.5) |

## The render feed

A ParticleSystem is its own placement. `SceneExtractor` emits one RenderItem
per path to it and does not walk its emitter, physics or geometry template.

| `RenderItem` member | Value |
|---|---|
| `geometry.node` | The `geometry` template for GEOMETRY; the ParticleSystem otherwise |
| `mesh` | The template mesh for GEOMETRY; empty otherwise |
| `material`, textures | From the ParticleSystem's `appearance` |
| `particles` | `ParticleDesc{node, type}`; empty on every other item |

The particles change every tick, so the item does not carry them. The
simulation reuses the frame arrays while particles are alive. Adjacent
particles of the same age share a colour and texture ramp evaluation within
that tick. Read the current frame or mesh by render id.

| Call | Returns |
|---|---|
| `particleFrame(id)` | `ParticleFrame`: `positions`, `velocities`, `sizes`, `ages`, `lifetimes`, `colors` (empty without a colour ramp) and `texCoords` (empty without a texCoord ramp), in the system's local frame |
| `particleMesh(id, cameraRight, cameraUp)` | The frame expanded into a `MeshData` in the local frame; the camera axes are world-space and orient SPRITE quads. Ramp colours become per-vertex colours unless the appearance has a Material (§40.4.5) |

`extract::particleMesh(frame, view, geometry, rampColors)` does the same
expansion from a frame a renderer already holds. For points, lines and quads
it allocates space for one, two and six vertices per particle respectively,
with consecutive indices and the same normal at every vertex.

| `geometryType` | Mesh |
|---|---|
| POINT | One point per particle |
| LINE | A segment of length `particleSize.y` along the velocity, centred on the particle (+Y at rest) |
| QUAD, TRIANGLE | A `particleSize` quad in the local XY plane facing +Z, as two triangles, not `solid` |
| SPRITE | The same quad spanned by the camera's right and up axes, textured with the whole texture |
| GEOMETRY | The template copied to each particle position; ramp colours colour copies without colours of their own |

An unknown `geometryType` reads as QUAD. Quads without a texCoord ramp map the
whole texture.

## Picking, bounds and export

| Topic | Behaviour |
|---|---|
| Pointer picking | Hits the live triangles of QUAD, TRIANGLE and GEOMETRY particles; POINT, LINE and SPRITE particles cannot be picked (§40.2.5) |
| Pick sensors | A ParticleSystem under a `pickTarget` is tested as the same live triangles and reported in `pickedGeometry` as the ParticleSystem. Sensors evaluate during the cascade, so they see the particles of the previous tick |
| Viewer collision | QUAD, TRIANGLE and GEOMETRY particles collide (`collide`, navigation and terrain following) by the same triangles; POINT, LINE and SPRITE particles do not |
| Bounds | The live particles as drawn (each point, line, quad or sprite, or the template at each position), recomputed every tick they change; the emitter, physics and template geometry do not count. Empty before the first particle. An authored `bboxSize` wins |
| glTF | Skipped (`GltfWriteReport::skippedParticles`) |

## Example renderers

| Renderer | Drawing |
|---|---|
| CPU reference | `particleMesh` each frame with the camera's axes; AUTO blends when a live ramp supplies alpha below one. A Material or template colours override the ramp. Blended particles sort by the system's origin |
| OpenGL PoC | `particleMesh` re-uploaded each frame for the main view's camera |

## How it is tested

- `ctest -R x3d_extract_tests` (`particles_test.cpp`): emission rate and `isActive`, `enabled` and `createParticles`, the cap, ExplosionEmitter, every emitter's placement and direction, force, massless particles and wind, BoundedPhysicsModel and VolumeEmitter containment, fast particles and long runs against boundaries near and far from the origin, two boundaries meeting in a corner, coarse frame steps, run-time boundary and `enabled` writes, out-of-range values, the triangle index against a test of every triangle, both ramps, every `geometryType` expansion, extraction, pointer picking, pick sensors, viewer collision and bounds.
- `examples/cpu_raster/tests/particle_render_test.cpp` and `examples/poc_renderer/tests/particle_gl_test.py` (the example renderers' ctest suites): QUAD particles in the material colour, SPRITE particles facing a side camera where QUAD particles are edge-on, the colour ramp without a Material, and in CPU a Material overriding the ramp and a disabled system.

## Related specs and ADRs

- ISO/IEC 19775-1 v4.0 §40 Particle systems component
- [ADR-0091](../../explanation/decisions/0091-particle-simulation-feed.md)
- [Extraction pipeline](extract.md)
- [Event cascade](event-cascade.md)
