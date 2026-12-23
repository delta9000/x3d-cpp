### Fixed

- Built with libc++ 18 or older, picks with a ray longer than about 1e19 and
  3D Tiles distances at extreme scales gave wrong results.
- `x3drc-serve` builds again without a JDK.
