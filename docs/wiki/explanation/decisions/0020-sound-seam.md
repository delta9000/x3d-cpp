---
title: "ADR-0020: Sound via an Engine-Agnostic AudioBackend Seam with a Dependency-Free Default Backend"
summary: The sound graph runs behind an engine-neutral AudioBackend, and a dependency-free DSP backend is always built.
tags: [adr, sound, seam, audio]
updated: 2026-12-23
related:
  - 0050-audio-pcm-and-ellipsoid-seam.md
  - 0087-audio-analysis-and-convolution.md
  - 0090-live-audio-host-hooks.md
  - 0105-binaural-tails-and-wide-buses.md
  - 0019-physics-seam.md
  - ../architecture.md
  - ../../reference/subsystems/sound.md
  - 0001-ext-firewall.md
  - 0012-no-external-math-lib.md
---

# ADR-0020: Sound via an Engine-Agnostic AudioBackend Seam with a Dependency-Free Default Backend

## Status

Accepted. Extended by [ADR-0050](0050-audio-pcm-and-ellipsoid-seam.md) (clips and
the Sound ellipsoid), [ADR-0087](0087-audio-analysis-and-convolution.md),
[ADR-0090](0090-live-audio-host-hooks.md) and
[ADR-0105](0105-binaural-tails-and-wide-buses.md).

## Context

The §16 nodes describe an audio graph. Running it needs signal processing, and
playing it needs an output device. The processing is plain mathematics that needs
no library. The device belongs to the host.

## Decision

- `runtime/sound/AudioBackend.hpp` is an abstract interface with opaque node
  handles, scalar parameters and bounded enums.
- `SoundSystem` reads the §16 graph and drives the interface.
- `BuiltinDspBackend` (`runtime/sound/dsp/`) implements it with the standard
  library only. It is part of the core build and has no option, unlike the
  physics engine of [ADR-0019](0019-physics-seam.md).
- The host pulls rendered samples and owns the output device.

## Consequences

**Positive:**

- Sound works and is tested in every build, with no audio hardware. Tests check
  levels and spectra of the rendered samples.
- Animated parameters need no extra mechanism. A ROUTE writes the field and
  `SoundSystem` passes the value on at the next tick.
- A host can supply its own engine behind the same interface.

**Trade-offs / costs:**

- The project maintains its own DSP code.

## Related

- [Architecture](../architecture.md)
- [Sound subsystem](../../reference/subsystems/sound.md)
- [ADR-0001: Ext firewall](0001-ext-firewall.md)
- [ADR-0012: No external math library](0012-no-external-math-lib.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-20-sound-seam-design.md)
