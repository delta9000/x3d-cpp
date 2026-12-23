### Added

- `x3d help <command>`, `--name=value` options, `--` before a file name that
  starts with `-`, and `-o -` for stdout.
- `x3d run` prints scene warnings and each Script's log on stderr, as
  `x3d sim` does.

### Changed

- `x3d` usage errors print the error and a pointer to `--help` instead of the
  whole usage text. A missing file or a directory is reported as such.
- The `x3d` warning prefixes `out-of-range:`, `proto/inline:` and `VRML97:` are
  now `range:`, `proto:` and `vrml97:`, the names `x3d validate` uses.

### Fixed

- `x3d` rejects option values with trailing text (`--fps 30x`, `--ticks 5.5`)
  and an option in place of a value (`-o --json` wrote a file named `--json`).
- `x3d convert`, `canonicalize`, `sim` and `run` name an Inline that did not
  load, and `extract`, `sim` and `run` a ROUTE the runtime drops.
- `x3d run` rejects a scenario line with extra or malformed arguments, a
  scenario path that is a directory, and exits 2 when stdout cannot be written.
- `x3d sim` says when the scene has rigid bodies and the build has no physics.
