---
title: "ADR-0087: Analyser snapshots and Convolver impulse responses"
summary: AudioBackend exposes rendered measurements by node and accepts replacement impulse responses.
tags: [adr, sound, audio, seam]
updated: 2026-12-02
related:
  - ../architecture.md
  - 0026-audiobackend-second-backend-swap-test.md
  - 0050-audio-pcm-and-ellipsoid-seam.md
  - ../../reference/subsystems/sound.md
---

# ADR-0087: Analyser snapshots and Convolver impulse responses

## Status

Accepted

## Context

`AudioBackend` accepts node parameters and returns destination PCM. Analyser
measures signal inside the graph, where the destination samples cannot recover
a particular node's input. Input channel counts and compressor reduction also describe individual
nodes. Convolver's input/output `buffer` can replace its impulse response
without replacing the surrounding graph.

## Decision

A host can request an owned snapshot with `analyserData(handle)`.
`measurements(handle)` returns the input channel count, the last analysis
bin count, and compressor reduction where available. Separating these calls
lets the scene publish scalar field changes without copying four arrays on
each cascade pass.

`setImpulseResponse(handle, samples)` replaces the authored PCM. The backend
owns the FFT, the partitioned convolution state and impulse spectra, panner playback state, and channel routing.
`removeNode(handle)` retires a node and its edges. The built-in backend also
releases its per-path playback history when a panner leaves the graph.

## Consequences

Backends without metering can inherit the empty measurements and snapshot.
Fixed-graph backends can retain detached handles until destruction. Hosts
rebuild backend binaries against the updated virtual interface.

## Related

- [Architecture](../architecture.md)
- [ADR-0026 · AudioBackend contract](0026-audiobackend-second-backend-swap-test.md)
- [ADR-0050 · PCM and spatial geometry](0050-audio-pcm-and-ellipsoid-seam.md)
- [Sound subsystem](../../reference/subsystems/sound.md)
