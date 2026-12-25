### Added

- `x3d_session_write` (C ABI minor 25), `Session.write` in Python and `Session::write` in Rust give the
  running scene, or a node of it, as X3D text with every change since it loaded.
- The desktop browser's "Save a copy" can save the world as it is now, with what users, Scripts and other
  programs changed in it. A glTF model or splat capture is then saved as X3D.

### Fixed

- `RuntimeSession::writeScene` and X3DRC `scene.export` failed on a PROTO instance whose interface leads to
  an enumerated list such as `FontStyle.justify`.
