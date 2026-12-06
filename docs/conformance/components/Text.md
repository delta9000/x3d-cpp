# Text — conformance

_Generated. Levels 1,2 · 3 nodes · profiles: Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| FontLibrary | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, V41-BINDINGS, V41-FONT-LIBRARY | X3DChildNode, X3DUrlObject |
| FontStyle | 1 | ✓ | — | — | DELTA-TEXT-OUTPUTS, ENC-VRML97-WRITE, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SEAM-TEXT-METRICS, TXT-1, TXT-2, TXT-4, TXT-5, TXT-ATLAS-LATIN1 | X3DFontStyleNode |
| Text | 1 | ✓ | ✓ | — | DELTA-PENDING-RESOURCES, DELTA-TEXT-OUTPUTS, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SEAM-TEXT-METRICS, TEXT-BOUNDS-EVENTS, TXT-1, TXT-2, TXT-4, TXT-5, TXT-ATLAS-LATIN1 | X3DGeometryNode |

## Findings

- **TXT-1** [major/FIXED] — §15.2.2.3: justify MIDDLE (minor axis) now centres the glyph BLOCK about the origin on both axes (was centring the baselines, lifting the block by ~one ascender).
  - TextLayout MIDDLE used firstBaselineMinor = totalBlockExtent/2, which centres baselines not the ascender/descender-bounded block. Fixed for horizontal (Y, both topToBottom) and vertical (X, both leftToRight); text_layout_test Test 11 updated to the spec-correct baselines (0.2 / -0.8).
- **TXT-2** [major/CLOSED] — §15.2.2.3: justify END (minor axis, horizontal, topToBottom=FALSE) mis-places the block (top edge of last line should be Y=0).
  - Fixed with the whole minor-axis table (Table 15.4/15.5): END with topToBottom FALSE now puts the top edge of the last line at Y=0, and the horizontal BEGIN/topToBottom TRUE and vertical FIRST/BEGIN/END placements that shared the error were corrected too (text_layout_test minor-justify table).
- **TXT-4** [major/CLOSED] — §15.2.2.3: justify END (minor axis, vertical, leftToRight=FALSE) mis-places columns (left edge of last column should be X=0).
  - Fixed: END with leftToRight FALSE puts the left edge of the last column at X=0, a column spanning [baseline + descender, baseline + ascender] as its quads do (text_layout_test minor-justify table).
- **ENC-VRML97-WRITE** [major/FIXED] — §ISO/IEC 14772-1 §6 and Annex A: VRML97 export preserves representable scene data and reports omissions.
  - vrml97_writer_test.cpp covers built-in defaults, string syntax, numeric narrowing, typed ROUTE and IS endpoints, prototype interfaces, child positions, resource URLs, and omission diagnostics. x3d_cli_test covers .wrl inference, explicit format selection, and output errors.
- **TXT-ATLAS-LATIN1** [major/FIXED] — §15.4.1, 15.4.2; Annex E FontStyle support: The optional stbtt atlas drops Latin-1 Supplement glyphs present in its supplied font.
  - glyph_atlas_tests.cpp: The atlas covers printable Basic Latin and Latin-1 Supplement with complete glyph boxes and raw advances.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-PENDING-RESOURCES** [major/FIXED] — §ISO/IEC 19775-1 15.4.2, 18.4.6: Pending textures and glyphs retry on later ticks and publish incremental completion.
- **TXT-5** [minor/CLOSED] — §15.2.2.2: family[] MFString fallback not iterated — should skip unsupported families and fall back to the next entry via the FontMetrics seam.
  - Fixed: FontStyle.family is read as the MFString it is (the enum-token read returned nothing, so every Text used SERIF) and resolved with resolveFontFamily — the first family the FontMetrics backend supports, else SERIF (text_extract_test family fallback).
- **SEAM-TEXT-METRICS** [minor/CLOSED] — §15.4.2, 15.4.1: Text used fixed ascent and descent for layout and stretched glyph quads to their advance cells.
  - Glyph boxes position text quads independently of pen advance. Font ascent and descent now determine line placement, reported layout bounds, and no-box glyph quads. Text extraction and geometry-bounds tests cover both orientations and writing directions with non-stub metrics.
- **DELTA-TEXT-OUTPUTS** [minor/FIXED] — §ISO/IEC 19775-1 15.4.1, 15.4.2: Incremental Text rebuilds refresh textBounds, lineBounds, and origin outputs.
- **V41-FONT-LIBRARY** [minor/FIXED] — §ISO/IEC 19775-1 v4.1 Text component: FontLibrary parsed and round-tripped but its url was not used to resolve FontStyle families.
  - SceneExtractor::fontLibraries() lists each FontLibrary whose load is TRUE (alias, url candidates, base url) and invalidateText() lays Text out again when the host's fonts change; the SDK opens no font file (ADR-0025). StbttFontLibrary loads the urls (AssetKind::Font) and serves each file's families and the alias through FontMetrics, Pending while loading, with an optional rebaked atlas; the PoC renderer uses it. Fonts are scene-wide, the first library providing a family wins, and a missing style uses the family's PLAIN face. autoRefresh and autoRefreshTimeLimit are not acted on.
- **TEXT-BOUNDS-EVENTS** [minor/FIXED] — §15.4.2: Text origin, lineBounds and textBounds are sent as events at the timestamp of each redraw, so ROUTEs from them run in the same tick.
  - TextSystem (runtime/events/TextSystem.hpp, attachStandardRuntime) lays each Text out with the session's FontMetrics when it attaches and when string, fontStyle, length, maxExtent or a field of its FontStyle changes, and posts all three outputs at that timestamp. A font change on the host (invalidateText, invalidateGlyphs, or a glyph that was still loading) lays it out again and posts the outputs that changed. Tests: text_extract_test "TextSystem outputs", tests/scenes/Text/text and Text/font-replacement-redraw.

