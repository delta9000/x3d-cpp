### Added

- The install has `lib/pkgconfig/x3d_c.pc` and `include/CX3D/module.modulemap`, so that Make, Meson,
  Zig, cgo and Swift (`import CX3D`) builds find the C library without CMake, also after the prefix
  moved.

### Changed

- The desktop browser's download page and guides call its packages development builds, not releases.
