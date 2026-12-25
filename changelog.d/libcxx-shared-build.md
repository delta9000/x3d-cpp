### Fixed

- `libx3d_c` works from a Clang and libc++ build tree on Linux whose runtime libraries are shared (the default
  there). Creating a session failed with `bad any cast`. Installed libraries were not affected.
