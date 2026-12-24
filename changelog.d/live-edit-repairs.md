### Added

- `RuntimeSession::createNodes` and `x3d_session_create_diagnostics` report what
  created text lost: unknown nodes and fields, bad values, unknown USE names,
  missing PROTO declarations and ROUTEs that do not bind (C ABI minor 20, Python
  `create_diagnostics()`).
- `X3DInterfaceRegistry::acceptsChild` says whether a node field takes a node.

### Changed

- Inserting or removing a root node or a PROTO instance no longer reads the
  whole scene. In a scene of 50,000 nodes the edit, its tick and its delta take
  under 1 ms instead of up to 740 ms, also beside a StaticGroup.
- `RuntimeSession::insertNode` and `x3d_session_insert` refuse a node type that
  the field does not take, such as a Box in `children`.

### Fixed

- A node written to a PROTO field that feeds several body fields goes to all of
  them or to none.
- A Group that holds a Script naming one of the Group's ancestors can be removed
  and inserted again.
- A PROTO instance keeps its interface when it is removed and put back.
- Fields that change while the events of a removal run reach the nodes that
  arrive in the same edit, and bounds and transforms are current for them.
- Reader messages about ClassicVRML text without a header name the right line.
