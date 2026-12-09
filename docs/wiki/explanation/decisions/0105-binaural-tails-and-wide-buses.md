---
title: "ADR-0105: Binaural HRTF, processing tails, wide buses and live routing"
summary: The built-in backend renders SpatialSound.enableHRTF with a spherical-head structural model, renders processor output after the last input frame or stop for tailTime, carries up to 32 channels with the Web Audio mixing rules, and the runtime rewires a node when its routing lists change.
tags: [adr, sound, seam]
updated: 2026-12-06
related:
  - ../../reference/subsystems/sound.md
  - 0020-sound-seam.md
  - 0087-audio-analysis-and-convolution.md
---

# ADR-0105: Binaural HRTF, processing tails, wide buses and live routing

## Status

Accepted

## Context

§16.4.17 SpatialSound asks for HRTF auralization when `enableHRTF` is true,
and ListenerPointSource carries the listener's `interauralDistance`. The
built-in backend only panned by equal power.

§16.3 gives every processing node a `tailTime`, the output it keeps producing
after its input falls silent. A stopped processor rendered silence from the
stop.

The X3D channel nodes follow Web Audio, whose buses carry up to 32 channels.
The backend mixed only mono and stereo, and the runtime wired `children`,
`source` and `outputs` once, at attachment.

## Decision

| Piece | Behaviour |
|---|---|
| HRTF | A structural model (Brown and Duda 1998): per ear, a Woodworth interaural delay of a spherical head, a one-pole one-zero head-shadow filter set by the angle of incidence, and five pinna echoes set by azimuth and elevation. The head radius is half of `interauralDistance`, 0.0875 m when unset. No measured HRIR set ships, so the SDK stays free of data files and licences |
| Tail | A processor can render for `tailTime` after the last input frame or its own stop. Following [Web Audio graph lifetime](https://www.w3.org/TR/2021/REC-webaudio-20210617/#AudioNode-actively-processing), a running input still supplies PCM when its samples are zero. Gain and Analyser have a zero tail (§16.4.12 and §16.4.1) |
| Buses | Every bus carries 1 to 32 channels. `SPEAKERS` mixes mono, stereo, quad and 5.1 by the Web Audio rules; other widths and `DISCRETE` copy channel to channel. Mergers and splitters take up to 32 inputs or outputs, and hosts render any width through `AudioBackend::renderChannels` |
| Live routing | Each update compares a node's routing lists with the ones it was wired from. A changed node's inputs are cleared through `AudioBackend::clearInputs` and wired again |
| Oversampling | WaveShaper `2X` and `4X` shape at the higher rate between windowed-sinc interpolation and decimation filters |

## Consequences

- A host gets binaural output from a stereo render with no HRIR data. A host
  that needs measured responses supplies another `AudioBackend`; the seam
  carries the flag and the ear spacing, not the filter.
- Reverbs and delays fade naturally at a stop instead of cutting off.
- `AudioBackend` gains `clearInputs` (pure virtual) and `renderChannels` (with
  a stereo default), and `NodeParams` and `Param` gain the HRTF, tail and
  oversampling fields. Backends outside the tree must implement `clearInputs`.
- Convolver reads `buffer` as one channel and Analyser arrays stay host
  snapshots: X3D has no field for an impulse response's channel count, and the
  analysis arrays are Web Audio methods, not fields.

## Related

- [Sound](../../reference/subsystems/sound.md)
- [ADR-0020: AudioBackend](0020-sound-seam.md)
- [ADR-0087: Analyser snapshots and Convolver impulse responses](0087-audio-analysis-and-convolution.md)
