### Fixed

- `x3d extract` now reports a walk or vertex limit and exits 2 without touching
  the destination. Use `--allow-partial` to write the available geometry with a warning.
- STL export keeps mirrored faces facing out and computes normals from the exported triangles.
