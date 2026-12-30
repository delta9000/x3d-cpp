### Added

- `x3d validate` and the `x3d view` page list hints: valid content that has no effect, such as a
  first view with nothing in it, a rotation in degrees, a surface that faces away, an animation
  nothing starts or a Script input without a function. They leave the exit code as it is;
  `--no-hints` turns them off. In code: `sceneHints` (C++), `x3d_session_hints` (C, minor 35),
  `Session.hints()` (Python) and `Session::hints` (Rust, with `Severity::Hint`).

### Fixed

- The spinning parts of lesson 6 and of the lab and village example worlds turn all the way round.
  They used to turn back at every half turn.
