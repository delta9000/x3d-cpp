### Added

- `MeshBuildOptions::maxSceneVertices` (C ABI minor 8: `max_scene_vertices`)
  limits the vertices of all the distinct meshes a session keeps, by default to
  64,000,000. Geometry past it is left out and reported through
  `RenderDelta::truncated` and `droppedForSize()`. Before, a 250 KB scene of
  NURBS patches could use all of a machine's memory. Raise the limit for a scene
  with more than 21 million distinct triangles.

### Changed

- All ParticleSystems of a scene together hold at most 2^22 particles.
- `RenderItem::lights` is a `LightSet`, shared by the placements that the same
  lights reach. `lightsOf()` is unchanged.

### Fixed

- A 5 KB scene whose DEF/USE graph multiplies lights or LocalFogs loads in about
  two seconds. It used to run for hours, comparing every light and fog with every
  placement.
