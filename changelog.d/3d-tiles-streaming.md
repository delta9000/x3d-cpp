### Changed

- 3D Tiles content that leaves the view stays loaded, up to a quarter of
  `resident_bytes`, so turning back does not fetch it again. A tick without views
  releases all of it.
- The default 3D Tiles limits are 16 MiB for a JSON document and 262,144 tiles.
  Switzerland's national buildings tileset did not fit the old ones.

### Fixed

- Moving away from a REPLACE tile keeps its loaded children on screen until the tile
  itself arrives. The branch went blank.
- A 3D Tiles view larger than the memory budget settles. It fetched the tiles that did
  not fit again and again.
- 3D Tiles models with more than a million vertices and feature IDs load.
- Tilesets without `geometricError`, with null `content` or `transform`, with an empty
  content bound, with `asset.gltfUpAxis` or that require `3DTILES_content_gltf` load.
