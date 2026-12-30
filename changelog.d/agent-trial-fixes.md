### Fixed

- An FBX camera imported with Assimp 5.3 or newer keeps its field of view. It came out at half the angle.
- `x3d validate` no longer calls a small face away from the origin non-planar when only the rounding of
  its coordinates to single precision bends it.
- `x3d validate` no longer says that an OrientationInterpolator runs backwards when two of its keys have
  opposite axes, as exported animations do for one steady turn.
- The MCP tool `x3d_edit` watches a new node by its DEF. Only the `$name` of the edit worked.
