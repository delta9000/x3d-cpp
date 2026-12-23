### Changed

- The nightly compiler matrix builds the `full` preset, so the C ABI, X3DRC and
  the optional backends are compiled and tested on GCC 11 and Clang 14. GCC 11
  runs with CMake 3.21.0, the oldest supported version, and a GCC build on arm64
  Linux joins the matrix.

### Fixed

- X3DRC and the C ABI compile with Clang 14, which crashed on
  `adapters/x3drc/src/codec.cpp`.
