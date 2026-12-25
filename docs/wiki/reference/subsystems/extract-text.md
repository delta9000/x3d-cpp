---
title: Text extraction
summary: How to prepare glyph requests and consume X3D Text layout outputs and glyph meshes.
tags: [subsystem, extract, text, font-metrics, text-layout]
updated: 2026-12-12
related:
  - ../../explanation/architecture.md
  - extract.md
  - extract-textures.md
  - generated-bindings.md
  - sdk-facade.md
  - system-font-metrics.md
  - ../../explanation/decisions/0082-text-presentation-contract.md
---

# Text extraction

## Purpose

The SDK resolves `Text` and `FontStyle` into glyph requests, runs §15 layout,
and extracts glyph quads. Extraction publishes `textBounds`, `lineBounds`,
and `origin` on the `Text` node. The host owns font discovery and files,
rasterization, signed-distance field generation and atlas allocation, texture
uploads, and antialiasing.

## Glyph preparation

With `x3d/extract.hpp` or `x3d/sdk.hpp`, use `sdk::textGlyphRequests(scene, fontMetrics)` for all
reachable `Text` nodes, or `sdk::textGlyphRequest(node, fontMetrics)` to
refresh one node after `string` or `fontStyle` changes. The single-node
query returns `std::nullopt` for other node types. The scene walk follows
the [node inspection order](sdk-facade.md#node-inspection), including inactive
branches, loaded Inline children, and instantiated PROTO peers, and visits each
`Text` identity once.

Each `sdk::TextGlyphRequest` supplies `node`, `families` (the authored fallback
list), `style` (the effective style), `resolvedFamily`, `scope` (the file that holds
the Text, as `FontKey::scope`; pass it to the single-node query) and `codepoints`. The
codepoints are UTF-32 and appear once each, in first-appearance order across
the `string` entries. The results own their request data and borrow `node`.
Keep the graph stable while reading it, including when enumerating on a loader
thread.

Pass the extractor's `FontMetrics` backend to select the same family under
§15.4.1. Resolution probes U+0041 in the authored family order and selects the
first family reporting Ready or Pending, with SERIF as the fallback. If you omit
the callback, the SDK selects the first family in the list or SERIF for an empty
list. Preparation calls the backend only for family resolution. The host can
then warm its atlas using the resulting family, style, and codepoints.

A family that a FontLibrary adds resolves once the host's backend serves it
([Font metrics](system-font-metrics.md#fontlibrary-x3d-41)); the host then
calls `SceneExtractor::invalidateText()` so Text is laid out in it.

The glyph path accepts shaped runs and validates Unicode input. It applies
glyph bearings in the writing direction and emits shape texture coordinates
separately from glyph-atlas coordinates. Live Text and FontStyle updates use
range checks.

## Key files

| File | Role |
|---|---|
| `runtime/geometry/FontMetrics.hpp` | Defines the [FontMetrics seam](system-font-metrics.md), including Ready, Pending, and Failed glyph results. |
| `runtime/geometry/TextLayout.hpp` | Pure §15 layout engine. No node or IO dependencies. Implements `computeTextLayout(FontStyleParams, TextParams, FontMetricsCallback) -> TextLayoutResult`: baseline-step, justify, per-line `length[]` stretch/compress, `maxExtent` compress-to-fit, and `lineBounds`/`textBounds`/`origin` output computation per ISO/IEC 19775-1:2023 §15.2.2.3, §15.4.1, §15.4.2. |
| `runtime/extract/TextGlyphRequest.hpp`, `runtime/extract/TextGlyphRequest.cpp` | `textGlyphRequest` and `textGlyphRequests` for one node or a scene, re-exported in `x3d::sdk` |
| `runtime/geometry/TextExtract.hpp` | Integration layer. Reuses the text readers and UTF-8 decoder in `runtime/geometry/GeometryBounds.cpp`, calls `computeTextLayout`, walks each line glyph-by-glyph through the `FontMetrics` seam, and emits quads into `MeshData`. |
| `runtime/events/TextSystem.hpp` | §15.4.2 outputs. Lays each `Text` out with the session's `FontMetrics` when it first attaches and when its `string`, `fontStyle`, `length`, `maxExtent` or any field of its `FontStyle` changes, and sends `origin`, `lineBounds` and `textBounds` as events at that timestamp, so ROUTEs from them run in the same tick (§4.4.8.3). Several Text nodes send in the order they were attached, which is scene order. When the fonts change (`SceneExtractor::invalidateText`, `invalidateGlyphs`, or a glyph that was still loading), it lays the text out again and sends the outputs that changed. Attached by `attachStandardRuntime` (or `attachText(scene, ctx, metrics)`); a `SceneExtractor` constructed after it, and `RuntimeSession`, hand it `MeshBuildOptions::fontMetrics`. |
| `runtime/extract/tests/text_layout_test.cpp` | Unit tests for `computeTextLayout` covering justification against Tables 15.4/15.5, vertical text, spacing, `length[]`, and `maxExtent`. |
| `include/x3d/tests/sdk_node_inspection_test.cpp` | Tests public scene and single-node glyph preparation. |
| `runtime/extract/tests/text_extract_test.cpp` | Tests glyph-box placement, layout output writeback, selective atlas revision updates, and mixed-atlas suppression and recovery. |
| `runtime/extract/tests/scene_extractor_snapshot_test.cpp` | Checks that Appearance transforms preserve glyph atlas UVs. |
| `runtime/scene/tests/geometry_bounds_test.cpp` | Checks line layout, output fields, glyph cells, and geometry bounds with non-stub font extents. |
| `runtime/io/stbtt/StbttFontMetrics.hpp` | Decoder-free header for the stb_truetype `FontMetrics` backend (ADR-0025 / metrics backend). Declares `makeStbttFontMetrics(FontFaceMap)` only; does not include `stb_truetype.h`. Part of the `x3d_stbtt` target (flag-gated, default OFF). |
| `runtime/io/stbtt/StbttFontMetrics.cpp` | Single TU where `stb_truetype.h` is included PRIVATE (`STB_TRUETYPE_IMPLEMENTATION` defined here). Reads unscaled advances via `stbtt_GetGlyphHMetrics`, derives `unitsPerEm` from the raw `head` table uint16 at offset 18 (big-endian). Returns `makeFailed()` for `.notdef` (glyph 0), unmapped family, or (file-path variant) non-PLAIN style. Also holds `makeStbttFaceMetrics` and `stbttFacesOf` for in-memory faces. |
| `runtime/io/stbtt/StbttGlyphAtlas.cpp` | Optional raster helper: bakes printable Basic Latin and Latin-1 Supplement into a bottom-up coverage atlas, with exact advances and bitmap-aligned glyph boxes/UVs. |
| `runtime/io/tests/glyph_atlas_tests.cpp` | Atlas bitmap/metrics oracle over all three bundled Liberation faces, boundaries, blank glyphs, and failure cases (`x3d_text_atlas_tests`). |
| `runtime/io/tests/font_metrics_tests.cpp` | `x3d_text_tests`: stb metrics and failure contract cases. |
| `runtime/extract/FontLibrary.hpp` | `FontLibraryDesc` and `collectFontLibraries`: the X3D 4.1 FontLibrary nodes `SceneExtractor::fontLibraries()` lists for the host's font backend ([Font metrics](system-font-metrics.md#fontlibrary-x3d-41)). |
| `runtime/io/stbtt/StbttFontLibrary.cpp` | `StbttFontLibrary`: loads FontLibrary fonts through a ResourceResolver and serves them, with the builtin faces, as metrics and an optional atlas. |
| `runtime/io/tests/font_library_tests.cpp` | `x3d_text_tests`: FontLibrary listing, loading, Pending, relayout and diagnostics. |

## Interfaces and seams

### Layout types

Excerpt from `runtime/geometry/TextLayout.hpp`.

```cpp
namespace x3d::runtime::extract {

struct FontStyleParams {
  float size = 1.0f; float spacing = 1.0f;
  bool horizontal = true; bool leftToRight = true; bool topToBottom = true;
  std::string justifyMajor = "BEGIN"; std::string justifyMinor = "FIRST";
};

struct TextParams {
  std::vector<std::string> strings;
  std::vector<float>       length;   // MFFloat; 0 = unconstrained
  float                    maxExtent = 0.0f;
};

struct LineBounds  { float width = 0.0f; float height = 0.0f; };
struct FontLineExtents { float ascent, descent; };
struct TextLayoutResult {
  std::vector<LineBounds>            lineBounds;
  std::vector<FontLineExtents>       lineExtents;  // [ascent, descent] in local units
  float textBoundsX, textBoundsY;
  float originX, originY, originZ;     // upper-left corner of textBounds (Z=0)
  std::vector<std::array<float, 2>>  lineBaselineOrigins;  // [X, Y] per line
};

using FontMetricsCallback =
    std::function<std::tuple<float, float, float>(const std::string&, float)>;
    // returns (natural_advance, ascender, descender)

TextLayoutResult computeTextLayout(
    const FontStyleParams&, const TextParams&, FontMetricsCallback);

// Axis-aligned 2D layout extent of a laid-out block (local Z=0 plane).
struct TextExtent2D { float minX, minY, maxX, maxY; bool empty; };
TextExtent2D textLayoutExtent(const FontStyleParams&, const TextLayoutResult&);

} // namespace x3d::runtime::extract
```

### Seam points

- On the minor axis, a line or column spans `[baseline + descent, baseline + ascent]`. BEGIN and END align the edge named by Tables 15.4/15.5 with the origin. MIDDLE centers the full span. Baselines are spaced by `size × spacing`. A glyph without a box uses its advance on the major axis and the same line extents on the minor axis.

- `lineBounds` reports each line's effective advance and font extent on the corresponding axes. `textBounds` measures the union of the line cells, and `origin` is its upper-left corner in the local XY plane.

- Pass the callback through `MeshBuildOptions::fontMetrics` at `SceneExtractor` construction. The default is `makeMonospaceStub()`.

- Reflection / generated-bindings seam — `readFontStyleParams` and `readTextParams` are shared with bounds in `GeometryBounds.cpp` and read all `Text` and `FontStyle` node fields via `geombounds::getField` and `geombounds::getNode` rather than casting to concrete node types.
    - Enum fields (`justify`, `style`) are read through the node-agnostic `getEnumString` reflection thunk, keeping `TextExtract.hpp` decoupled from the generated enum-class types.
    - The XML, ClassicVRML and JSON readers resolve explicit empty `FontStyle.justify` strings to the default for their position. The major default is `BEGIN` and the minor default is `FIRST`.

- With `BoundsSystem::setFontMetrics`, the geometry-bounds path (`runtime/geometry/GeometryBounds.cpp`) runs the same layout and uses `textLayoutExtent` as the `Text` node's local AABB. This covers the advance cells. Explicit glyph boxes can overhang those cells. Without the callback, the layout uses `makeMonospaceStub()`, as the mesh does.

- SceneExtractor Text dispatch — inside `SceneExtractor`, the geometry dispatch hook detects a `Text` geometry node and calls `buildTextMesh` to produce the glyph-quad `MeshData`. The node's `outputOnly` fields come from `TextSystem`, not from extraction. The produced `MeshData` carries `isGlyphMesh=true` and `solid` from `Text.solid` (default FALSE, two-sided; §15.4.2). The consumer uses `isGlyphMesh` to route the render item to a text-shader path.

### Glyph atlas meshes

`MeshData::atlas` holds the host's `GlyphAtlasId` when the mesh contains
textured glyphs. Each extractor tracks an `atlasRevision` per atlas, starting
at zero and persisting across full snapshots. When you rebuild an atlas or
move a glyph's UVs, publish the updated glyph data, then call
`SceneExtractor::invalidateGlyphs(atlasId)` on the extractor thread for each
extractor that uses it. Invalidate the previous atlas if a glyph moves to a
different atlas. With a `RuntimeSession`, get the extractor through
`session.extractor()`.

The call increments the revision. The next `delta()` can consume the
invalidation within the same scene tick and report rebuilt visible items in
`RenderDelta::updatedGeometry`. An inactive placement gets the current mesh
when selected again.

All Ready glyphs with atlas UVs in one `Text` must report the same atlas ID.
If the IDs differ, extraction suppresses the mesh and still publishes layout
outputs. Invalidating any of the reported IDs rechecks that `Text`. If a
placement begins or stops drawing, it appears in `added` or `removed`,
respectively. An atlas ID of zero selects the implicit atlas for callbacks
that omit the field.

Glyph-atlas `texcoords` address coverage or distance fields and bypass
surface-map transforms. Surface texturing of `Text` is out of scope.

## FontMetrics seam

See [Font metrics](system-font-metrics.md) for the callback, adapter contract,
and metrics backend configuration.

### Optional glyph atlas

- `makeStbttGlyphAtlas` is a consumer-side helper in `x3d_stbtt`; the headless
  SDK still does no rasterization.
- It bakes U+0020–U+007E and U+00A0–U+00FF from each mapped face, covering the
  printable Basic Latin and Latin-1 Supplement repertoire required by
  [Immersive Annex
  E](https://www.web3d.org/documents/specifications/19775-1/V4.0/Part01/immersive.html).
- DEL/C1 controls, codepoints outside those ranges, missing glyphs, and
  unmapped families resolve to Failed.
- This is bounded repertoire support, not general Unicode or shaping. Path
  faces are PLAIN and serve every style; in-memory faces (`makeStbttFaceAtlas`)
  carry their own style.
- The CPU rasterizer's separate built-in 8x8 font remains ASCII-only.
- The atlas packs each complete bitmap with transparent padding, including
  tall accents and overhangs.
- Bottom-up UVs and `hasGlyphBox=true` geometry describe the same pixel
  rectangle relative to the baseline.
- Box coordinates are raster-pixel aligned (resolution dependent);
  `advanceEm`, ascent, and descent retain the raw font metrics.
- Space and non-breaking space retain their advance with empty boxes.
- `emPx` selects pixels per em, clamped to at least 8.
- `x3d_text_atlas_tests` compares every supported glyph's atlas pixels against
  an isolated stbtt rasterization across SERIF/SANS/TYPEWRITER at 8, 17, and
  64 px per em.
- It verifies bottom-up orientation, unclipped ink, no overlap/stray ink,
  glyph box/UV alignment, exact advances, blank spaces, range boundaries, and
  failures.
- A UTF-8 `Text` extraction case verifies the resulting quad placement and
  UVs, including non-breaking-space advance before the next visible glyph.

### Build and run

```bash
cmake -S. -B build-font -G Ninja -DX3D_CPP_BUILD_STBTT=ON -DX3D_CPP_BUILD_TESTS=ON
cmake --build build-font --target x3d_text_tests x3d_text_atlas_tests
ctest --test-dir build-font --output-on-failure -R x3d_text
```

## Related

- [Extraction pipeline](extract.md)
- [Texture Extraction](extract-textures.md)
- [Generated bindings](generated-bindings.md)
- [SDK facade](sdk-facade.md)
- [ADR-0082: Text presentation contract](../../explanation/decisions/0082-text-presentation-contract.md)
- [Architecture](../../explanation/architecture.md)
