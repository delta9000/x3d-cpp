---
title: "ADR-0050: Decoded PCM and the Sound Ellipsoid Cross the AudioBackend Seam"
summary: "The runtime fetches and decodes audio clips and hands them to the audio backend once; Sound's ellipsoids cross as geometry."
tags: [adr, sound, seam, audio, immersive]
updated: 2026-12-25
related:
  - 0090-live-audio-host-hooks.md
  - 0105-binaural-tails-and-wide-buses.md
  - 0020-sound-seam.md
  - 0026-audiobackend-second-backend-swap-test.md
  - ../../reference/subsystems/sound.md
  - 0046-loadsensor-assetresolver-oracle.md
---

# ADR-0050: Decoded PCM and the Sound Ellipsoid Cross the AudioBackend Seam

## Status

Accepted. Live sources followed in [ADR-0090](0090-live-audio-host-hooks.md),
head-related filtering in [ADR-0105](0105-binaural-tails-and-wide-buses.md), and movie
sound that decodes while it plays in [ADR-0052](0052-movie-audio-buffer-source.md).

## Context

The classic `Sound` node (§16.4.17) and its `AudioClip` source did not fit the
audio interface of [ADR-0020](0020-sound-seam.md). A clip has to be fetched and
decoded somewhere, and `Sound` fades between two ellipsoids that no existing
distance model described. The rule that positions cross the interface and gains do
not ([ADR-0026](0026-audiobackend-second-backend-swap-test.md)) had to hold.

## Decision

- **The samples of a clip cross once.** A `Buffer` source node receives the whole
  decoded clip when it is created. Each tick sends only the playback state, the rate and the
  gain. The backend keeps the position and resamples.
- **The runtime fetches and decodes.** `SoundSystem` gets bytes from the host's
  `AssetResolver` and samples from an injected `AudioDecoder`. The default decoder
  does nothing. `runtime/io/wav/` holds a WAV decoder hosts can use.
- **Ellipsoids cross as geometry.** `DistanceModel::Ellipsoid` carries the
  location, direction, four lengths, intensity and `spatialize`. The backend
  computes the level: full inside the inner ellipsoid, falling linearly in decibels
  to −20 dB at the outer one, silent beyond it.

Rejected: letting the backend load the url, which would put I/O in every backend,
and streaming blocks on each render call, which would make every backend manage
buffering.

## Consequences

- Clips, textures and Inlines all use the host's one resolver.
- A clip stays in memory, decoded, while its node exists.
- A new audio format needs a decoder and no change to the interface.
- `Sound.priority` stays in the runtime. `SoundSystem` picks the sounds to play under
  a voice limit and disables the output of the others.

## Related

- [Sound subsystem](../../reference/subsystems/sound.md)
- [ADR-0046: LoadSensor](0046-loadsensor-assetresolver-oracle.md)
