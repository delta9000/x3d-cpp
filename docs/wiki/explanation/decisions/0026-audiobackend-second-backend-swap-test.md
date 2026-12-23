---
title: "ADR-0026: Second AudioBackend (miniaudio) + Headless Swap-Test as the Genericity Proof"
summary: miniaudio matched the built-in DSP on level, spectrum and spatial behaviour, which proved AudioBackend generic; it was removed because nothing used it.
tags: [adr, seam, genericity, audio, audiobackend, miniaudio, swap-test, ci-gate, thesis]
updated: 2026-12-23
related:
  - 0020-sound-seam.md
  - 0022-scriptengine-second-backend-swap-test.md
  - ../architecture.md
  - ../../reference/subsystems/sound.md
  - ../../reference/seam-matrix.md
  - 0024-textureresolver-second-backend-swap-test.md
---

# ADR-0026: Second AudioBackend (miniaudio) + Headless Swap-Test as the Genericity Proof

## Status

Accepted (2026-06-24). The miniaudio backend was removed on 2026-11-05.

## Context

[ADR-0020](0020-sound-seam.md) defined `AudioBackend` with one implementation, the
built-in DSP. [ADR-0022](0022-scriptengine-second-backend-swap-test.md) asks for a
second. miniaudio has its own oscillators, filters and spatializer, and it renders
to memory without an audio device, so CI could run it.

## Decision

**Positions cross the interface, gains do not.** A backend receives the source and
listener poses and the distance model, and computes panning and attenuation
itself. If the runtime passed gains, it would be the spatial engine and every
backend would only copy it.

**Two correct backends produce different samples**, so the comparison used these
criteria:

| Part | Criterion |
|---|---|
| Oscillator, filter and gain | RMS within 2%, energy at the signal frequency within 5%, or 15% near a filter's cutoff |
| Spatial sound | The nearer ear is louder, a centred source is symmetric, and level falls with distance in every distance model |

Both backends passed with no change to the interface. miniaudio was then removed
with its test and CI job, because no consumer selected it.

## Consequences

- `AudioBackend` is a stable interface, and a backend may use any panning law.
- The built-in backend's own tests keep the spatial criteria.
- Nothing in the tree compares two audio engines any more, so a later change to
  the interface is no longer checked for assumptions of the built-in one.

## Related

- [Architecture](../architecture.md)
- [Sound subsystem](../../reference/subsystems/sound.md)
- [Seam matrix](../../reference/seam-matrix.md)
- [ADR-0024: Second TextureResolver backend](0024-textureresolver-second-backend-swap-test.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-24-audio-seam-genericity-design.md)
