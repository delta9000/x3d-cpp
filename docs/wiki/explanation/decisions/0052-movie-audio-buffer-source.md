---
title: "ADR-0052: Movie audio uses the existing PCM Buffer source"
summary: A MovieTexture used as a Sound source plays its audio track through the clip mechanism of ADR-0050.
tags: [adr, sound, movie, audio, seam]
updated: 2026-12-24
related:
  - 0041-moviedecoder-seam-royalty-free-defaults.md
  - 0050-audio-pcm-and-ellipsoid-seam.md
  - ../../reference/subsystems/sound.md
---

# ADR-0052: Movie audio uses the existing PCM Buffer source

## Status

Accepted

## Context

Sound.source accepts MovieTexture (§16.4.17). The MovieDecoder callback in
ADR-0041 returns video frames. SoundSystem already turns decoded AudioClip PCM
into an AudioBackend Buffer node under ADR-0050. Adding audio samples to every
video frame would duplicate the audio track and tie audio delivery to the
renderer frame rate.

## Decision

The host opens a movie once, for its pictures and its sound, and hands the sound
to `SoundSystem::setMovieTrack(movie, PcmTrack)`. The track becomes one Buffer
node that keeps its channels. Without a track the source stays silent. No public
SDK header includes a codec or opens media.

A `PcmTrack` is a function that writes any range of frames. The Buffer reads a
short window ahead of its playhead, so a long movie is never held decoded.

The Buffer follows MovieTexture `isActive` and `isPaused`. Its PlaybackRate is
the speed captured by MediaTimeSystem at activation, including the active
`set_speed` rule, and its position follows the movie's clock, so a seek, a loop
and reverse playback keep sound and picture together. The host reports the
movie's duration with `reportMovieDuration`; SoundSystem does not infer it from
the track.

`runtime/io/plmpeg/` supplies `Movie`, whose `sound()` reads the MP2 stream of an
MPEG program stream. Raw elementary video has no sound. A host can pass a track
of its own decoder for other formats.

## Consequences

The compressed movie stays in memory while it plays. Sound decodes on the thread
that renders it, and pictures can decode on another. Fetching, `load` and
autoRefresh are the host's work for the whole movie. Tests cover a Sound with a
synthetic track across activation, pause, resume, stop, loops and reverse
playback, and MP2 program-stream fixtures through the pl_mpeg adapter.

## Related

- [ADR-0041: MovieDecoder Seam — Royalty-Free Codecs Ship, Encumbered Codecs Plug In](0041-moviedecoder-seam-royalty-free-defaults.md)
- [ADR-0050: Decoded PCM and the Sound Ellipsoid Cross the AudioBackend Seam](0050-audio-pcm-and-ellipsoid-seam.md)
- [Sound (§16 audio graph)](../../reference/subsystems/sound.md)
