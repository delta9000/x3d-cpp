### Added

- `<x3d-viewer>`: `drawing = false` runs a world without drawing it, for tests on a machine without a GPU, and
  `screenPoint()` gives the place on the page where a point of the world shows.

### Changed

- Browser viewer: the `unload` event of `X3DBrowser` is now `worldunload`.

### Fixed

- Browser viewer: Chromium no longer logs "Permissions policy violation: unload is not allowed in this document".
