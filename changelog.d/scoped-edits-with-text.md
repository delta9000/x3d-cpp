### Changed

- Loading, swapping or removing an Inline, and inserting or removing a node, no
  longer replaces the whole render feed because the scene holds a `Text` or a
  `FontLibrary`. The delta lists only what changed, and the glyph handler is not
  asked again for Text that stays. A `FontLibrary` that arrives or leaves still
  replaces the feed.
- A new or edited `Text` has its mesh built once. Its `origin`, `lineBounds` and
  `textBounds` events had it built a second time.

### Fixed

- Equal `Text` nodes in two files no longer share one mesh when a `FontLibrary`
  gives the files different fonts.
- Removing the last `InlineGeometry` refreshes the font list in the next delta
  even when the font belongs only to the geometry's source file.
