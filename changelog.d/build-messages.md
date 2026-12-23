### Added

- Configure ends with a summary of the compiler, build type and
  `X3D_CPP_BUILD_*` options, and warns about a compiler older than GCC 11 or
  Clang 14.

### Changed

- A project that adds x3d-cpp with FetchContent, or with `add_subdirectory`
  without `EXCLUDE_FROM_ALL`, builds only the x3d-cpp targets it links and no
  longer installs x3d-cpp's tools and licence files into its own prefix.
- The `install` preset no longer builds the examples and benchmark tools.

### Fixed

- Configure without git, or with an optional backend whose system package is
  missing, names what to install and the option that needs it.
- `cmake --install` on a directory that is not built stops before it writes
  files.
