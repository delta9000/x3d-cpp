### Changed

- The time `scene.describe` takes for a reused node grows with the size of what is above it, and no
  longer with the square of it.

### Fixed

- X3DRC edits refuse a node in a PROTO body that a Script of the same body also names. It passed for a
  node of the scene.
- `scene.describe` names the instance (`body`) for a node of a StaticGroup in a PROTO body.
