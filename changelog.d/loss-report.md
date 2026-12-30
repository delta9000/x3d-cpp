### Added

- `x3d import`, `convert` and `extract` take `--report <file>`, which writes what was dropped or
  approximated as JSON with the nodes concerned, and `--fail-on-loss`, which exits 4 when something
  other than metadata was dropped.
- `x3d extract` names what glTF and STL cannot hold: shapes hidden by a Switch or LOD, Text (written
  as blank rectangles), volumes, particles, sound, Scripts, sensors, physics and other nodes.

### Fixed

- `x3d extract` no longer writes the box of a volume, particles or the scene of a RenderedTexture
  to STL.
- `x3d validate --json` stays valid JSON when a name or path is not valid UTF-8.

### Changed

- **Breaking:** `x3d convert` exits 4 instead of 2 when it stops because content would be lost.
- **Breaking:** import warnings are `ImportWarning` objects (`message`, `content`, `effect`, `count`)
  instead of strings.
