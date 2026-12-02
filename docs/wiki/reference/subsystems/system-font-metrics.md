---
title: Font metrics
summary: The FontMetrics callback supplies advances, font extents, glyph boxes, and atlas coordinates, with optional stb_truetype implementations.
tags: [subsystem, font, metrics, seam, stb-truetype, stbtt, contract]
updated: 2026-12-02
related:
  - ../../explanation/architecture.md
  - ../seam-matrix.md
  - extract-text.md
  - ../../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md
  - ../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md
---

# Font metrics

The host callback in `runtime/extract/FontMetrics.hpp` is available through
`x3d/sdk.hpp`.

```cpp
using FontMetrics = std::function<GlyphResult(const FontKey&)>;
```

`FontKey` selects a family, style, and codepoint. `GlyphResult` carries `Ready`,
`Pending`, or `Failed` and `GlyphMetrics`. Layout uses these metrics without
opening font files. See [Text extraction](extract-text.md) for layout rules.

## Metrics contract

| `GlyphMetrics` members | Contract |
|---|---|
| `advanceEm` | Raw advance divided by units per em. Use the integer font metrics for this division. Layout scales the result by `FontStyle.size`. |
| `ascent`, `descent` | Font-wide metrics in em units. Report ascent as nonnegative and descent as nonpositive. Layout scales both by `FontStyle.size`. |
| `hasGlyphBox`, `bearingX`, `sizeX`, `sizeY`, `top` | Set the flag to supply the glyph box relative to the pen in em units. With the flag clear, extraction uses the advance cell and the line's font extents. |
| `hasAtlasUv`, `u0`, `v0`, `u1`, `v1`, `atlas` | Set the flag to supply the UV rectangle in bottom-left-origin coordinates and a host-assigned `sdk::GlyphAtlasId` (`std::uint64_t`). Metrics-only adapters leave the flag clear. See the [glyph atlas mesh contract](extract-text.md#glyph-atlas-meshes) for identity and invalidation. |

Return `Failed` for an absent codepoint, including glyph index zero. Return
`Pending` when a render-time glyph is still being prepared. A Pending glyph in
the authored text schedules a retry on a later tick. A Pending response to a
family or font extents probe alone leaves extraction on its normal schedule.

Layout reads font extents from the first Ready glyph on each line. For a line
with no Ready glyph, including an empty line, it tries U+0041 in the resolved
family and uses the stub extents if the probe yields no Ready result. Return the
same font extents for each glyph in a face.

`makeMonospaceStub()` returns Ready metrics with an advance of 0.6 em, an
ascent of 0.8 em, a descent of −0.2 em, and the atlas flag clear. These are
fixed-pitch approximation values.

## stb implementation

Enable `X3D_CPP_BUILD_STBTT` for `x3d_stbtt`.
`runtime/io/stbtt/StbttFontMetrics.hpp` exposes
`makeStbttFontMetrics(FontFaceMap)`. It loads mapped font faces lazily and
caches them by path. Missing families, missing glyphs, and unsupported styles
fail. The metrics implementation accepts PLAIN faces.

`makeStbttGlyphAtlas` supplies the atlas path described in
[Text extraction](extract-text.md#optional-glyph-atlas). Font buffers outlive
the stb font structures that refer to them.

`runtime/io/tests/font_metrics_tests.cpp` covers metrics and failure cases;
`glyph_atlas_tests.cpp` covers raster boxes, advances, and UVs.

## Related

- [Architecture](../../explanation/architecture.md)
- [Seam matrix](../seam-matrix.md)
- [ADR-0025: Second FontMetrics Backend (FreeType) + Advance Swap-Test as the Genericity Proof](../../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md)
- [ADR-0024: Second TextureResolver Backend (wuffs) + Decode Swap-Test as the Genericity Proof](../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md)
