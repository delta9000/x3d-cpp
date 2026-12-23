---
title: "ADR-0090: Live audio through host hooks"
summary: Stream and microphone sources pull PCM from a host callback; stream destinations push rendered blocks to a host sink.
tags: [adr, sound, audio, seam]
updated: 2026-12-23
related:
  - 0050-audio-pcm-and-ellipsoid-seam.md
  - 0087-audio-analysis-and-convolution.md
  - ../../reference/subsystems/sound.md
---

# ADR-0090: Live audio through host hooks

## Status

Accepted

## Context

`StreamAudioSource` and `MicrophoneSource` name live audio by
`streamIdentifier` or `mediaDeviceID`. `StreamAudioDestination` names a stream
that receives the rendered graph. ADR-0050 passes decoded PCM once, at node
creation, which cannot carry an unbounded stream. Capture devices, WebRTC
peers and recorders belong to the host, and the SDK takes no dependency on any
of them.

## Decision

- `NodeKind::Stream` is a source whose `NodeParams::input` is an
  `AudioInputCallback`. The backend calls it once per render call while the
  source is enabled and active, and every pull path in that call shares the
  block. It returns mono or stereo frames at the render rate.
  `setAudioInput(handle, callback)` replaces it.
- `SoundSystem` asks a host `AudioInputOpener` for the callback with an
  `AudioStreamRequest` (kind, node, `streamIdentifier`, `mediaDeviceID`). It
  asks again when either field changes or the opener is replaced. A null
  callback is a silent source.
- A `StreamAudioDestination` is a `Destination` node outside the audible
  `render` index. `renderStreams(frames, rate, channels)` renders each one and
  passes an `AudioStreamOutput` to the host `AudioOutputSink`.
- A destination's `isActive` is whether it is enabled and was rendered since
  the previous update, since only the host knows whether it renders.

## Consequences

- Live input is not resampled: a panner's Doppler pitch does not apply to it.
- Backends that switch over `NodeKind` or `Param` add `Stream` and the
  `Loop`, `LoopStart` and `LoopEnd` buffer parameters.
- The host chooses the rate, block size and channel count of every stream.

## Related

- [ADR-0050: Decoded PCM and the Sound Ellipsoid Cross the AudioBackend Seam](0050-audio-pcm-and-ellipsoid-seam.md)
- [ADR-0087: Analyser snapshots and Convolver impulse responses](0087-audio-analysis-and-convolution.md)
- [Sound](../../reference/subsystems/sound.md)
