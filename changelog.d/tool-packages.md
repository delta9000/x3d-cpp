### Added

- Nightly development builds of the `x3d` and `x3drc-serve` tools and of the `x3d_c` and `x3drc` Python
  packages for Linux, macOS and Windows on the download page. The `x3d_c` wheel contains the C library.

### Fixed

- On Windows the tools find the Java Script host in `share/x3d_cpp` beside `bin`, so `--java` works
  from an installed prefix.
- The install and the browser viewer carry the licence texts of all the third-party code they contain.
