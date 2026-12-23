---
title: "ADR-0025: Second FontMetrics Backend (FreeType) + Advance Swap-Test as the Genericity Proof"
summary: stb_truetype and FreeType returned identical glyph advances, which proved FontMetrics generic; FreeType was removed because nothing used it.
tags: [adr, seam, genericity, fontmetrics, freetype, stb-truetype, swap-test, ci-gate, thesis]
updated: 2026-12-23
related:
  - 0022-scriptengine-second-backend-swap-test.md
  - ../architecture.md
  - ../../reference/seam-matrix.md
  - 0023-assetresolver-second-backend-swap-test.md
  - 0024-textureresolver-second-backend-swap-test.md
---

# ADR-0025: Second FontMetrics Backend (FreeType) + Advance Swap-Test as the Genericity Proof

## Status

Accepted (2026-06-24). The FreeType backend was removed on 2026-11-05.

## Context

Text layout asks a `FontMetrics` callback for each character's advance width and,
if the host has them, atlas coordinates or outlines. The SDK opens no font file.
The only implementation was a monospace stub, so the callback had never met a real
font.

## Decision

- `runtime/io/stbtt/StbttFontMetrics` implements the callback with stb_truetype,
  behind `X3D_CPP_BUILD_STBTT`.
- FreeType served as the independent second backend required by
  [ADR-0022](0022-scriptengine-second-backend-swap-test.md). Advances had to be
  exactly equal: both read the same integers from the font's `head` and `hmtx`
  tables and do one float division, so any difference would be a bug.
- A character the font lacks returns `GlyphStatus::Failed`, not a guessed width.
- A backend loads the faces it is given. It does not synthesize bold or italic.
- The FreeType backend was then removed because no consumer selected it.

## Consequences

- `FontMetrics` and its key and result types are a stable interface.
- The stb backend supplies metrics and an atlas, checked by `x3d_text_tests` and
  `x3d_text_atlas_tests`.
- A host that needs shaping or synthetic styles supplies its own callback.

## Related

- [Architecture](../architecture.md)
- [Seam matrix](../../reference/seam-matrix.md)
- [ADR-0023: Second AssetResolver backend](0023-assetresolver-second-backend-swap-test.md)
- [ADR-0024: Second TextureResolver backend](0024-textureresolver-second-backend-swap-test.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-24-fontmetrics-seam-genericity-design.md)
