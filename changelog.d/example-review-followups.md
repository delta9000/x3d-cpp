### Changed

- A document parsed without a base URL now resolves its relative URLs against the session's
  `baseUrl`. The session's base was ignored for such a document before.
- Extension declarations no longer list `metadata`, since every PROTO instance has it. Scenes that
  still declare the field load as before.

### Fixed

- Range checks convert every authored angle from the file's unit first, such as
  `CylinderSensor.diskAngle`, `Arc2D.endAngle` and the cones of a SpatialSound.
- Validation reports a LineSet, TriangleFanSet or TriangleStripSet that asks for more vertices than
  its coord has points.
- Metadata given to a PROTO instance reaches its node without an interface field of that name.
- `SceneBuilder`: adding a node over the one in an SFNode field unbinds the DEF names that went with
  the old node, as `remove` does.
