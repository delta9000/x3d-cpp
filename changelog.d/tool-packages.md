### Added

- Nightly development builds of the `x3d` and `x3drc-serve` tools and of the `x3d_c` and `x3drc` Python
  packages for Linux, macOS and Windows on the download page. The `x3d_c` wheel contains the C library.

### Fixed

- On Windows the tools find their data in `share/x3d_cpp` beside `bin`, so `x3d view` and `--java` work
  from an installed prefix.
