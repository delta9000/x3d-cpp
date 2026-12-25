### Changed

- The segments of a line share the vertex where they meet, so line meshes hold about half the
  vertices and their indices are no longer 0, 1, 2 and so on.

### Fixed

- Dashed and dotted lines (`LineProperties.linetype`) show on curves in every renderer. The pattern
  started again at each segment, so a circle or a finely divided curve looked solid.
- The OpenGL example renderer draws line patterns. It drew every line solid.
