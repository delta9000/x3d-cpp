---
title: "ADR-0041: MovieDecoder Seam — Royalty-Free Codecs Ship, Encumbered Codecs Plug In"
summary: The host supplies movie frames through a MovieDecoder callback; the tree includes only permissively licensed, royalty-free codecs.
tags: [adr, seam, movietexture, video, codec, licensing, royalty-free, pl-mpeg, theora]
updated: 2026-12-25
related:
  - 0052-movie-audio-buffer-source.md
  - ../architecture.md
  - ../../reference/subsystems/system-texture-decode.md
  - ../../reference/seam-matrix.md
  - 0022-scriptengine-second-backend-swap-test.md
  - 0024-textureresolver-second-backend-swap-test.md
  - 0025-fontmetrics-second-backend-swap-test.md
  - 0026-audiobackend-second-backend-swap-test.md
---

# ADR-0041: MovieDecoder Seam — Royalty-Free Codecs Ship, Encumbered Codecs Plug In

## Status

Accepted (2026-06-27). The Theora backend was removed on 2026-11-05.

## Context

The runtime already tracks MovieTexture time and tells the renderer which movie a
surface uses. A renderer also needs the picture for that time.

Video codecs bring licensing problems that images and fonts do not. FFmpeg is LGPL
or GPL depending on its build, and H.264 and H.265 need patent licenses whatever
the decoder's own license. The default build has to stay free of both.

## Decision

**One callback.** `MovieDecoder` (`runtime/extract/MovieDecoder.hpp`) takes a url
and a media time and returns an RGBA frame, `Pending` or `Failed`. While a frame is
pending the renderer keeps the last one, so drawing never waits. The time already
accounts for looping and speed.

**What ships.** A codec may be included only if its library is permissively
licensed and the format is free of royalties.

| Codec | Where |
|---|---|
| MPEG-1 | pl_mpeg, `runtime/io/plmpeg/`, optional. Covers the MovieTexture files of the NIST suite |
| H.264, H.265 and others under patent license | The host's own callback |

**How it is tested.** Two video backends rarely read the same file, so their output
cannot be compared. Each backend passes one contract test on its own clip: pending
before the first frame, the last frame held at the end, seeking backwards, and
failure on a foreign or truncated file. `MultiFormatMovieDecoder` picks a backend
from a file's first bytes.

Theora, the second backend, passed the same contract and was removed because no
consumer used it.

## Consequences

- No codec is a dependency of the core. The C library decodes MPEG-1 when it is
  built with pl_mpeg, and a C host asks for each movie's pictures and sound
  ([movies](../../reference/c-api/render-feed.md#movies)).
- A host that needs a patented format makes that licensing decision itself.
- The sound track goes through the audio interface
  ([ADR-0052](0052-movie-audio-buffer-source.md)).

## Related

- [Architecture](../architecture.md)
- [Texture decoding](../../reference/subsystems/system-texture-decode.md)
- [Seam matrix](../../reference/seam-matrix.md)
- [ADR-0022: Second ScriptEngine backend](0022-scriptengine-second-backend-swap-test.md)
- [ADR-0024: Second TextureResolver backend](0024-textureresolver-second-backend-swap-test.md)
- [ADR-0025: Second FontMetrics backend](0025-fontmetrics-second-backend-swap-test.md)
- [ADR-0026: Second AudioBackend](0026-audiobackend-second-backend-swap-test.md)
