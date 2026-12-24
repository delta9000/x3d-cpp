### Added

- `x3d_session_advance_viewer` (C ABI minor 20), with `X3DExecutionContext::advanceViewer`,
  `Session::advance_viewer` in the Rust crate and `advanceViewer()` in `x3d.js`: time for the
  viewer alone, while a host holds the scene's time.

### Fixed

- In a paused world of the desktop browser, the arrow keys, W, A, S and D and a gamepad's sticks did
  nothing, WALK did not fall, and going to a viewpoint or, by a double click, to an object did not
  move the view.
