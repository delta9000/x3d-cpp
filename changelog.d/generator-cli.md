### Changed

- `x3d-cpp-gen` compiles its smoke test in parallel batches: about half a minute on
  four cores instead of five minutes.
- `x3d-cpp-gen` prints a short summary instead of a line per file; `--verbose` lists
  the UOM corrections and changed files. New `--version`.
- `x3d-cpp-gen` replaces its output only once the whole tree is generated, keeps the
  timestamps of unchanged files, and warns about C++ files left from another UOM.

### Fixed

- `x3d-cpp-gen` reports a bad `--out`, `--templates`, `--spec-version` or formatter
  as one error instead of a traceback, and says when a spec is malformed XML or not
  a UOM. A missing compiler is reported before generating.
- `x3d-cpp-gen --spec-version 4` tagged 4.0 nodes with the wrong version; the option
  now requires MAJOR.MINOR.
- `x3d-cpp-gen` no longer links node sources left from another UOM into its smoke
  test, and accepts compiler commands such as `CXX="ccache g++"`.
