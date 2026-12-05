---
title: Texture decoding
summary: TextureResolver pixels, optional stb and Wuffs decoders, DDS layers and volumes, NRRD volumes, and format routing.
tags: [subsystem, texture, decode, seam, stb-image, wuffs]
updated: 2026-12-03
related:
  - ../../explanation/architecture.md
  - ../seam-matrix.md
  - extract-textures.md
  - system-asset-io.md
  - ../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md
  - ../../explanation/decisions/0023-assetresolver-second-backend-swap-test.md
---

# Texture decoding

`runtime/extract/TextureResolver.hpp` defines `TextureResolver`, a host callback
from URL to `TexturePixelResult`. The result is `Ready`, `Pending`, or `Failed`.
Ready pixels are tightly packed straight-alpha RGBA8 with a bottom-left origin.
The default null resolver always fails.

Inline PixelTexture pixels are already decoded. URL-backed textures use the
resolver supplied by the host. See [texture extraction](extract-textures.md).

## Implementations

Enable the corresponding CMake option and link its library:

| Option | Library | Factory header |
|---|---|---|
| `X3D_CPP_BUILD_STB` | `x3d_stb` | `runtime/io/stb/StbTextureResolver.hpp` |
| `X3D_CPP_BUILD_WUFFS` | `x3d_wuffs` | `runtime/io/wuffs/WuffsTextureResolver.hpp` |

The no-argument factories load local files. The stb overload taking an `AssetResolver` fetches bytes, propagates
Pending/Failed, and decodes Ready bytes in memory. Decoder-library types remain private to the implementations.

## DDS, cube-map and volume images

Both implementations dispatch `DDS ` bytes to `runtime/io/dds/DdsDecode.hpp`.
It supports first-level 2D images, six-face cube maps and volumes with
uncompressed channel masks or BC1/BC2/BC3 compression. Cube layers use X3D
order: front, back, left, right, top, bottom; a face absent from a partial
cube decodes as opaque white. A volume (the `DDSCAPS2_VOLUME` flag or a DX10
3D dimension, depth at most 4096) decodes to `TexturePixels::depth` slices,
slice 0 first. Unsupported arrays, truncated data and a mip count above a
full chain (`bit_width(max(width, height))` levels) fail. A cube fails before
its six-layer result is allocated unless every present face's top level is in
the file.

## NRRD volumes

Both implementations dispatch `NRRD` bytes to
`runtime/io/nrrd/NrrdDecode.hpp`, the §33.4.2 ImageTexture3D volume format,
decoding to `TexturePixels` with `depth` slices.

| Header field | Supported |
|---|---|
| `encoding` | raw, gzip (`gz`), ascii (`text`, `txt`), hex |
| `type` | every signed and unsigned integer size, float, double |
| `endian` | little and big |
| `dimension` / `sizes` | 2 to 4; a fourth axis, or a first axis whose `kinds` is a colour or vector kind, holds 1 to 4 channels |
| `byte skip`, `line skip` | yes |
| `data file` (detached header), bzip2 | rejected (Failed) |

Sizes are at most 4096 per axis and 2^28 texels. Storage grows with the data
that is present, not with `sizes`: an ascii file shorter than its header
claims fails without reserving the header's count.

Unsigned 8-bit samples are used as is; other types are scaled from their
minimum-maximum range to 0-255. One channel is grey, two grey and alpha,
three RGB, four RGBA, and `TexturePixels::components` records the count.

## Format routing

`runtime/extract/MultiFormatTextureResolver.hpp` supplies
`makeMultiFormatTextureResolver` and `sniffImageFormat()`. It chooses a registered
decoder by magic bytes before invoking it. TGA uses a conservative header check.
A selected decoder's `Failed` result remains a decode failure; it does not mean
try every other decoder.

## Decode comparison boundary

`runtime/io/tests/texture_decode_tests.cpp` compares stb and Wuffs results on
controlled 8-bit PNG, BMP, GIF, and TGA fixtures without color-management chunks.
These lossless fixtures require equal dimensions and RGBA bytes. JPEG is outside
this exact-equality boundary. DDS exercises a shared decoder, so equality there
is not independent implementation evidence.

The decision is recorded in
[ADR-0024](../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md).

## Related

- [Architecture](../../explanation/architecture.md)
- [Seam matrix](../seam-matrix.md)
- [Asset resolution](system-asset-io.md)
- [ADR-0023: Second AssetResolver/IO Backend (S3 SDK) + Behavioral Swap-Test as the Genericity Proof](../../explanation/decisions/0023-assetresolver-second-backend-swap-test.md)
