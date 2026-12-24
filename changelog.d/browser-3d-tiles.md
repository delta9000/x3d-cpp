### Added

- The desktop browser opens 3D Tiles tilesets and loads the tiles that the view needs.
- `x3d_session_show_tiles` makes the selected tiles children of a node in a running
  scene, so its lights, picking, collision and render feed include them.
  `x3d_tileset_frame_of` says where to put a tileset shown by itself (C ABI minor 14).
  In C++ these are `ManagedChildren`, `tiles::placedDocumentOf` and `tiles::frameOf`.
