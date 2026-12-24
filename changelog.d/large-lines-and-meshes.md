### Fixed

- The desktop browser and the wgpu host draw a mesh larger than the GPU's storage binding limit, such as an
  ElevationGrid with 4 million vertices. Before, one such mesh stopped the whole world. A shape that still
  cannot be drawn is left out and reported.

### Changed

- Lines draw much faster in the desktop browser and in live CAVE views. On a software GPU at 1920 x 1080, a
  frame with 20,000 segments takes 64 ms instead of 2.2 s.
- The window no longer sorts every shape in each frame to find the camera of a layer.
