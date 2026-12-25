### Changed

- The desktop browser opens its first world sooner: it compiles the usual shaders while
  the window opens, on a thread of their own, and all tabs share them.
- The desktop browser draws a world that stands still only 4 times a second, and at once
  when something changes.
- `x3d_doc_validate` no longer works out the profile and version that fit, which it did not
  report. `ValidateOptions::fits` turns them off in C++.

### Fixed

- The desktop browser read the whole world again for every picture once a frame took longer
  than 30 ms.
