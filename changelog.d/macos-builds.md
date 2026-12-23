### Fixed

- x3d-cpp builds for macOS 13.3 to 15 with
  `CMAKE_OSX_DEPLOYMENT_TARGET=13.3`. It needed macOS 26, the first whose C++ library reads
  floating-point numbers with `std::from_chars`. Configure stops for a target
  older than 13.3.
- A Mac with Homebrew's mold links again: the build keeps Apple's linker.
- The Assimp import backend builds with Assimp 6, which Homebrew installs.
- `x3d run` scenarios report `fps 2x` as an unexpected `x` on macOS too.
- The mise tasks run on macOS, which has no `nproc`.
