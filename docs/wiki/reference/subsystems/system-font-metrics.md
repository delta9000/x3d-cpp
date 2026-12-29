---
title: Font metrics
summary: The FontMetrics callback supplies advances, font extents, glyph boxes, and atlas coordinates, with optional stb_truetype implementations and X3D 4.1 FontLibrary loading.
tags: [subsystem, font, metrics, seam, stb-truetype, stbtt, contract, font-library, x3d-4.1]
updated: 2026-12-29
related:
  - ../../explanation/architecture.md
  - ../seam-matrix.md
  - extract-text.md
  - ../../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md
  - ../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md
---

# Font metrics

The host callback in `runtime/geometry/FontMetrics.hpp` is available through
`x3d/sdk.hpp`. C hosts supply it as `x3d_session_options.glyph_handler`
([C API](../c-api/render-feed.md#text-glyphs)).

```cpp
using FontMetrics = std::function<GlyphResult(const FontKey&)>;
```

`FontKey` selects a family, style, and codepoint, and carries
`FontStyle.language` (§15.4.1, an RFC 5646 tag; empty when unset) for a backend
that picks language-specific glyphs. `ScreenFontStyle.language` is passed the
same way, and `textGlyphRequest` reports it as `TextGlyphRequest::language`. `node` is
the Text the glyph is for and `scope` the file that holds it
([FontLibrary](#fontlibrary-x3d-41)). `GlyphResult` carries `Ready`,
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

Fonts may come from a scene, so the vendored header is patched
(`vendor/stb_truetype-bounds.patch`) to keep every read inside the file. These
limits also apply to file faces:

| Limit | Value | Past it |
|---|---|---|
| Tables in a font, faces in a collection | 256, 1024 | the font, or the later faces, are skipped |
| `head.unitsPerEm` | at least 16 | the font fails |
| Compound glyph nesting, components, vertices | 16, 256, 2^17 | the glyph has no ink |
| Glyph size in the atlas | 8 em | the glyph keeps its advance and has no ink |

The in-memory variants take `FontFaces` (family, style, shared font bytes and
the face index in a collection) instead of file paths:

| Function | Result |
|---|---|
| `makeStbttFaceMetrics(FontFaces)` | Metrics as above. A key's style picks the family's face with that style, else its PLAIN face, else its first face. The first face per (family, style) wins. |
| `makeStbttFaceAtlas(FontFaces, emPx)` | The atlas bake with the same face choice. |
| `stbttFacesOf(bytes)` | One face per font in a file (several for a collection), named by its typographic family (name ID 16, else 1), with the style its `head.macStyle` bits give. Empty when the bytes are not a font, and a face is skipped when its table directory or 54-byte `head` table lies past the end of the bytes (stb_truetype does not check either). |

## FontLibrary (X3D 4.1)

The SDK opens no font file. `SceneExtractor::fontLibraries()`
(`runtime/extract/FontLibrary.hpp`) lists each FontLibrary reachable from the
scene roots whose `load` is TRUE, in discovery order, as of the last snapshot
or delta:

| `FontLibraryDesc` field | Meaning |
|---|---|
| `node` | The FontLibrary. |
| `family` | The alias; empty when only the file's own family names apply. |
| `urls` | The authored url candidates, in order. |
| `baseUrl` | The directory of the document that authored the node. |
| `scopes` | The files whose Text can use the font, as `FontKey::scope` numbers them: the one that holds the node and each file around it, out to the main world (0). |
| `refreshGeneration` | [autoRefresh](system-asset-io.md#autorefresh) count; a change makes the descriptor differ, so the backend loads the library again. |

The list also holds the libraries in the rest of a file that an InlineGeometry
[takes its geometry from](inline-expand.md), and in the Inlines of that file.

The host's font backend loads the libraries and serves their families through
FontMetrics:

- A family of a library counts as supported only for a key whose `scope` is in
  the library's `scopes`. A scene uses the fonts of its Inlines, and an Inline
  does not see those of the scene around it (4.1 draft §15.4.1).
- A PROTO or EXTERNPROTO instance belongs to the file that places it.
- `runtime/scene/FontScopes.cpp` numbers the files. A loaded Inline keeps its
  number.
- No library may replace the fonts of the families SERIF, SANS and TYPEWRITER
  (§15.2.2.2). The backend leaves such an alias out.

`SceneExtractor::invalidateText()` lays every Text out again on
the next delta, even within the same tick, including Text that drew no glyph
and deselected Text; call it when the set of fonts the backend serves
changes, because family resolution can change. `invalidateGlyphs(atlas)`
refreshes only the Text bound to that atlas.

`StbttFontLibrary` (`runtime/io/stbtt/StbttFontLibrary.hpp`) is that backend
for stb_truetype:

| Member | Behaviour |
|---|---|
| constructor `(FontFaceMap builtin, ResourceResolver fetch, int atlasEmPx = 0)` | `builtin` maps families such as SERIF to files. `fetch` reads url candidates with `AssetKind::Font`. `atlasEmPx` > 0 also bakes a glyph atlas. |
| `update(fontLibraries)` | Loads new or changed libraries, asks again for ones still loading, and keeps the rest. Returns true when the served fonts changed. |
| `metrics()` | A FontMetrics that follows later updates. Each key gets the libraries of its `scope`. Library fonts come before builtin ones, except that no library serves SERIF, SANS or TYPEWRITER. A family that a loading library's `family` names answers Pending. |
| `atlas()`, `atlasRevision()` | The current atlas and a counter that changes when it is rebaked. |
| `families()` | Each loaded alias and file family name. |
| `diagnostics()` | `Unresolved` when every candidate failed, `Malformed` when the bytes are not a font. |

A file's faces are served under their own family names. The alias also names
them when the file holds a single family. A face for each style the file
holds (for example a separate FontLibrary per bold file) serves that
FontStyle.style; other styles use the family's PLAIN face.

A host calls `update(extractor.fontLibraries())` after each delta and, when
it returns true, `invalidateText()` (and uploads `atlas()` again). The PoC
renderer does this; the CPU renderer draws Text with its built-in glyphs and
loads no fonts.

`runtime/io/tests/font_metrics_tests.cpp` covers metrics and failure cases;
`glyph_atlas_tests.cpp` covers raster boxes, advances, and UVs;
`font_library_tests.cpp` covers the FontLibrary listing, loading by alias and
file name, Pending while loading, relayout, diagnostics and which files see a font.

## Related

- [Architecture](../../explanation/architecture.md)
- [Seam matrix](../seam-matrix.md)
- [ADR-0025: Second FontMetrics Backend (FreeType) + Advance Swap-Test as the Genericity Proof](../../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md)
- [ADR-0024: Second TextureResolver Backend (wuffs) + Decode Swap-Test as the Genericity Proof](../../explanation/decisions/0024-textureresolver-second-backend-swap-test.md)
