### Added

- X3DRC editors can add, move and remove nodes and ROUTEs in a running scene with
  [`update.structure`](https://delta9000.github.io/x3d-cpp/reference/x3drc/#editing-the-structure). New
  nodes come as X3D text. A request happens in one tick or not at all. It is off until the policy names a
  role with `structure`, and an editor cannot bring in code, urls or connections.
- The X3DRC op `send` reaches inputOnly fields such as `set_bind` and `resetTime`.
- `RuntimeSession::checkEdits` tells whether `editScene` would take a batch, and `readNodes` reads scene
  text without making its nodes part of the session.

### Changed

- `RuntimeSession::placements` names the interface field of a PROTO instance for a node that stands in
  its body through that field.
- Adding or removing root nodes no longer takes time in proportion to the number of root nodes, and many
  nodes inserted into one list are written together.
