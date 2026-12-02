---
title: "ADR-0082: Analyser snapshots and Convolver impulse responses"
summary: AudioBackend exposes rendered measurements by node and accepts replacement impulse responses.
tags: [adr, sound, audio, seam]
updated: 2026-12-02
related:
  - ../architecture.md
  - 0026-audiobackend-second-backend-swap-test.md
  - 0050-audio-pcm-and-ellipsoid-seam.md
  - ../../reference/subsystems/sound.md
---

# ADR-0082: Analyser snapshots and Convolver impulse responses

## Status

Accepted

## Context

`AudioBackend` accepts node parameters and returns destination PCM. Analyser
measures signal inside the graph, where the destination samples cannot recover
a particular node's input. X3D channel output counts also describe individual
nodes. Convolver's input/output `buffer` can replace its impulse response
without replacing the surrounding graph.

## Decision

The seam adds `analyserData(handle)` and `outputChannelCount(handle)` for the
latest render. `setImpulseResponse(handle, samples)` replaces a Convolver's
authored PCM and resets its convolution history. The new methods have default
implementations for backends without these node capabilities. FFT and filter
state stay in the backend.

Channel nodes use ordinary graph connections. A merger assigns channels by
connection order. A splitter output uses a selector on the appropriate index.
Panners receive world positions and velocities. The backend derives the
Doppler ratio with its spatial DSP.

## Consequences

- Hosts can copy a complete Analyser window without pulling extra audio.
- The render interface still accepts the same mono and stereo buffers.
- Measurement is available after the host renders audio. A backend without
  metering returns no snapshot and reports zero channels.
- Existing source implementations can inherit the defaults. Hosts rebuild
  backend binaries against the updated virtual interface.

## Related

- [Architecture](../architecture.md)
- [ADR-0026 · AudioBackend contract](0026-audiobackend-second-backend-swap-test.md)
- [ADR-0050 · PCM and spatial geometry](0050-audio-pcm-and-ellipsoid-seam.md)
- [Sound subsystem](../../reference/subsystems/sound.md)
