### Added

- C ABI minor 7: `x3d_session_item_order` (`SceneExtractor::placementOrder()`)
  lists the live placements in the order a fresh snapshot gives them, for a host
  to draw in.

### Fixed

- The browser and native WebGPU renderers draw an edited scene like a fresh load
  of it. A surface shown late used to draw after the rest of the scene, so
  coplanar surfaces and blended surfaces at one distance came out differently.
  Their distance is now measured in the CPU rasterizer's precision.
- The native wgpu host no longer crashes Mesa's lavapipe driver on Text with an
  image texture.
