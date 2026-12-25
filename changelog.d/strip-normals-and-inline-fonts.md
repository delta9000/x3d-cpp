### Added

- C ABI minor 28: `scope` in `x3d_glyph_request` and `x3d_text_request`, and `scopes` in `x3d_font_library_data`, say
  which file a Text and a font come from. A host that loads fonts compares them.

### Fixed

- The Text of an Inline no longer uses the FontLibrary fonts of the scene around it. A scene still uses those of its
  Inlines.
- With `normalPerVertex` FALSE, each triangle of a fan or strip takes its own vector from the Normal node, where the
  whole fan or strip took one.
