### Added

- [Members of the drawing data](docs/wiki/reference/subsystems/extract-members.md) lists what `MeshData`, `MaterialDesc`, `TextureRef`, `LightDesc`, `CameraDesc` and `BackgroundDesc` hold.
- `sdk::TexturePixelsRef`, `sdk::ExtendedSamplerParams`, `sdk::BoundaryMode`, `sdk::MagFilter` and `sdk::MinFilter` are in `x3d/extract.hpp`.

### Fixed

- `runtime/events/X3DSceneBridge.cpp` no longer gives a false `-Wfree-nonheap-object` warning in a GCC 13 build with `-O2`.
