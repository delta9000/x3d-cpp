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
  value, checks `--listen` before it loads the scene and names the
  scene file it cannot load.
- **Breaking:** `x3drc-serve` exits 1 on a usage error and 2 when the scene does not load or the port is
  taken, as `x3d` does; it was the other way round. `x3drc-mcp` exits 1 on a command line that does not
  parse, not 2.
- `x3d run` and `x3d render` say `failed to parse` for a scene that does not parse, as the other commands do.

### Fixed

- `x3drc-serve`, and so `x3drc-mcp --serve`, loads glTF, BVH and splat files that an Inline names, as
  `x3d render` does, and prints the warnings about a scene that the `x3d` commands print.
- `x3drc-serve --console` with a directory exits 2 in place of aborting, and `--limit maxPictureSide`
  refuses a value outside 1 to 8192.
- `x3d run --batch` exits 2 when it cannot write to stdout.
- The corpus tools read `--limit 5x` as 5.
