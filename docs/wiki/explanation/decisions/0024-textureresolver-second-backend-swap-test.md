---
title: "ADR-0024: Second TextureResolver Backend (wuffs) + Decode Swap-Test as the Genericity Proof"
summary: stb_image and Wuffs decode the same lossless images to identical pixels, which proves the TextureResolver callback generic.
tags: [adr, seam, genericity, textureresolver, decode, stb-image, wuffs, swap-test, ci-gate, thesis]
updated: 2026-12-23
related:
  - 0022-scriptengine-second-backend-swap-test.md
  - ../architecture.md
  - ../../reference/subsystems/system-texture-decode.md
  - ../../reference/seam-matrix.md
  - 0023-assetresolver-second-backend-swap-test.md
---

# ADR-0024: Second TextureResolver Backend (wuffs) + Decode Swap-Test as the Genericity Proof

## Status

Accepted (2026-06-23)

## Context

`TextureResolver` turns image bytes into RGBA8 pixels with a bottom-left origin.
The core decodes nothing itself. [ADR-0022](0022-scriptengine-second-backend-swap-test.md)
asks for a second independent backend before an interface counts as generic.

Images are untrusted input, and image decoders have a long record of memory bugs.
That made Wuffs, whose memory safety is checked at compile time, the useful second
choice.

## Decision

| Backend | Option | License |
|---|---|---|
| stb_image (`runtime/io/stb/`) | `X3D_CPP_BUILD_STB` | MIT or public domain |
| Wuffs v0.3.4 (`runtime/io/wuffs/`) | `X3D_CPP_BUILD_WUFFS` | Apache-2.0 |

`x3d_texture_tests` decodes the same PNG, BMP, GIF and TGA files through both and
requires byte-equal pixels, equal sizes and equal failures for corrupt input.

The comparison covers lossless formats only:

- Two correct JPEG decoders may differ, because the standard leaves the inverse
  transform and chroma upsampling open.
- Wuffs 0.3 has no Netpbm decoder, so PNM has nothing to compare against.

## Consequences

- `TextureResolver`, `TexturePixels` and `TextureResolveStatus` are a stable
  interface.
- A host that decodes untrusted images can choose the memory-safe backend.
- Both options are OFF by default, which keeps the default build free of
  Apache-2.0 code.
- JPEG agreement is not checked.

## Related

- [Architecture](../architecture.md)
- [Texture decoding](../../reference/subsystems/system-texture-decode.md)
- [Seam matrix](../../reference/seam-matrix.md)
- [ADR-0023: Second AssetResolver backend](0023-assetresolver-second-backend-swap-test.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-23-textureresolver-decode-design.md)
