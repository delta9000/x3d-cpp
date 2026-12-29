### Added

- `x3d render` draws a scene as a PNG with the CPU reference renderer, from a
  Viewpoint, a point or framing a node or the scene, at any time and after a scenario of
  input. It says why an empty picture is empty and exits 3.
- `at T click NODE` and `at T click X Y` in an `x3d run` scenario press and
  release a sensor, an Anchor or a shape where the view shows it, or say what is
  in the way. In C++, `sessionView`, `aimAtNode` and `aimAtPoint`.

### Fixed

- `x3d_cpu_raster --animate` runs the scene's Scripts and prints their output.
