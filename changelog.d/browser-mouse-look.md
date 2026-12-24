### Added

- FPS mouse look in the desktop browser's View menu: in WALK and FLY a click captures the mouse, which then
  turns the head, and Esc gives it back.
- `x3d_session_nav_look_delta` (C ABI minor 24), with `NavigationSystem::lookDelta`,
  `Session::look_delta` in the Rust crate and `lookDelta()` in `x3d.js`.

### Fixed

- The desktop browser starts with a C library built without DIS.
