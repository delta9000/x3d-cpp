---
title: Texture decoding
summary: TextureResolver pixels, optional stb, Wuffs and KTX2 decoders, DDS layers and volumes, NRRD, DICOM and .vol volumes, and format routing.
tags: [subsystem, texture, decode, seam, stb-image, wuffs, ktx2]
updated: 2026-12-23
related:
  - ../../explanation/architecture.md
  - ../seam-matrix.md
  - extract-textures.md
  - system-asset-io.md
  - ../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md
  - ../../explanation/decisions/0023-assetresolver-second-backend-swap-test.md
---

# Texture decoding

`runtime/geometry/TextureResolver.hpp` defines `TextureResolver`, a host callback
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
| `X3D_CPP_BUILD_KTX2` | `x3d_ktx2` | `runtime/io/ktx2/Ktx2TextureResolver.hpp` |

The stb and Wuffs decoders refuse an image of more than 128 Mi texels (512 MiB of
RGBA8) from its header. The no-argument factories load local files. The stb overload taking an `AssetResolver` fetches bytes, propagates
Pending/Failed, and decodes Ready bytes in memory. Decoder-library types remain private to the implementations.

## KTX2 images

`makeKtx2TextureResolver()` reads 2D ETC1S (BasisLZ) and UASTC LDR 4×4
images. UASTC blocks may be stored directly or compressed with Zstandard.
The option defaults to off and the `full` preset enables it. When enabled,
the stb and Wuffs resolvers also dispatch KTX2 bytes to this backend.

The resolver returns mip level zero as bottom-left RGBA8 and honors
`KTXorientation`. `TexturePixels` carries a single resolution. Array layers,
cube faces, volumes and premultiplied alpha are rejected. Input and RGBA8
output are each limited to 256 MiB, sides to 16,384 texels and mip counts to
a full chain. The decoder checks the byte ranges and expanded block sizes
for every level before transcoding.

## DDS, cube-map and volume images

The stb and Wuffs implementations dispatch `DDS ` bytes to `runtime/io/dds/DdsDecode.hpp`.
It supports first-level 2D images, six-face cube maps and volumes with
uncompressed channel masks or BC1/BC2/BC3 compression. Cube layers use X3D
order: front, back, left, right, top, bottom; a face absent from a partial
cube decodes as opaque white. A volume (the `DDSCAPS2_VOLUME` flag or a DX10
3D dimension, depth at most 4096) decodes to `TexturePixels::depth` slices,
slice 0 first. Unsupported arrays, truncated data and a mip count above a
full chain (`bit_width(max(width, height))` levels) fail. A cube fails before
its six-layer result is allocated unless at least one face is present and every
present face's top level is in the file.

## NRRD volumes

The stb and Wuffs implementations dispatch `NRRD` bytes to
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

## DICOM volumes

The stb and Wuffs implementations dispatch DICOM Part 10 files (`DICM` at byte 128) to
`runtime/io/dicom/DicomDecode.hpp`, another §33.4.2 recommended format. Each
frame is one depth slice, and the first stored row of a frame is the top of
the image.

| Data element | Supported |
|---|---|
| Transfer syntax | implicit VR little endian, explicit VR little and big endian, deflated explicit VR little endian, RLE lossless |
| Photometric interpretation | MONOCHROME1, MONOCHROME2; RGB and YBR_FULL at 8 bits, either planar configuration |
| Bits allocated / stored | 8, 16 or 32 allocated; samples masked to bits stored and sign-extended when pixel representation is 1 |
| Rescale slope / intercept, window center / width | applied; the first window uses the PS3.3 linear function |
| JPEG, JPEG-LS, JPEG 2000 and other encapsulated syntaxes, PALETTE COLOR | rejected (Failed) |

Without a window, monochrome values map from the volume's minimum-maximum
range to 0-255. Values that a huge rescale slope takes to infinity do not set
that range. MONOCHROME1 is inverted so that higher values are darker.
Sides are at most 4096, the volume at most 2^28 texels, and sequences nest
at most 16 deep.

## .vol volumes

Paul Bourke's volume format, the [VOL] reference of §33.4.2, has a five-line
ASCII header (comment, grid size, cell size, lower corner, data type and byte
order) followed by cells with x fastest. It has no magic number, so the stb and Wuffs
implementations try `runtime/io/vol/VolDecode.hpp` after every format that has
one, and a file is .vol only when its whole header parses (including a data
type in the table below) and its data is long enough.

| Data type | Result |
|---|---|
| 1, 2, 4 bits per cell (packed most significant bit first) | levels spread evenly over 0-255 |
| 8 bits | copied |
| 16-bit signed short, 32-bit signed int, either byte order | scaled from the volume's minimum-maximum range to 0-255 |

The cell size and lower corner place the grid in world space and do not
affect the texture. Sides are at most 4096 and the volume at most 2^28
texels.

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
