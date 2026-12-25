### Added

- `x3d::sdk` names for the types that `RuntimeSession::editScene()`, `authored()` and `createNodes()` use (`SceneEdit`,
  `SceneEditStep`, `SceneEditCheck`, `NodeSlot`, `NodePlace`, `SceneTreeRow`, `SceneRoute`, `SceneTextProblem`,
  `AuthoredScene`), and for `BrowserState`, `BrowserProperty` and `RenderingProperties`.

### Fixed

- A RenderedTexture that only an author's shader samples is drawn, and its scene runs. The shader used to read white.
- glTF export writes a shape that a scale animation grows from zero. The shape and its animation used to be left out.
- With `normalPerVertex` FALSE, each quadrilateral of a QuadSet or IndexedQuadSet takes one vector from the Normal node.
  The vectors used to go to the vertices.
- A FontLibrary no longer replaces the fonts of the families SERIF, SANS and TYPEWRITER.
