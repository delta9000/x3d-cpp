### Added

- Python: `Session.x3drc_listen()` and `x3drc_disconnect()`. A `PickHit` has the `shape`, the
  `geometry` and the `path` of the hit.
- The Rust crate builds against an installed library with `X3D_C_PREFIX`, or its header alone with
  `X3D_C_INCLUDE_DIR`.

### Fixed

- Files whose Inlines lead back to each other no longer load another round of copies on every
  tick, which could hang a host. An Inline that fails at the load and again on the first tick is
  reported once.

### Changed

- `x3d convert` and `x3d import` write X3D JSON for an `.x3dj` output name.
