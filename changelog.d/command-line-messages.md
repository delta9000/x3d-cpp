### Changed

- `x3d_corpus_sweep`, `x3d_corpus_audit`, `x3d_cave_bench` and
  `x3d_runtime_tick_profile` have `--help` and say what is wrong with a command
  line. They exit 1 on a usage error and 2 on a failure, as `x3d` does; the
  corpus tools exited 64 and the benchmark tools the other way round.
- `x3d run` rejects a `send` value that does not parse as the field's type; it
  used to post a repaired value, such as FALSE for `maybe`. A `watch` that names
  no field of its node prints a warning.
- `x3d import` with an unknown `--backend` is a usage error (exit 1).
- `x3drc-serve` takes `--name=value` options, refuses an option in place of a
  value, checks `--listen` before it loads the scene (exit 2) and names the
  scene file it cannot load.

### Fixed

- The corpus tools read `--limit 5x` as 5.
