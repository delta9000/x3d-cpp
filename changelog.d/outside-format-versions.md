### Added

- [API stability](docs/wiki/reference/api-stability.md#formats-and-protocols) lists every format and
  protocol that other programs read, with its version and what raises it.
- `x3d validate --json`, the `--report` of `x3d import`, `convert` and `extract`, and the
  `extras.x3d` objects of an exported GLB have the key `format`, now 1. Import reads a GLB without
  it as before, and leaves `extras.x3d` in another format out with a warning.
- The [scenario lines](docs/wiki/reference/scene-suite.md#scenario) of `x3d run` and the keys of
  `x3d sim --json` are documented.

### Changed

- **Breaking:** `x3d sim --json` prints an object, `{"format": 1, "ticks": [...]}`. The array it
  printed before is now `ticks`.
- **Breaking:** the runtime checks the version that an external Script host offers in
  `session.hello`. A host that offers none, or only versions the runtime does not speak, does not
  start, and the Script's log names both versions.
