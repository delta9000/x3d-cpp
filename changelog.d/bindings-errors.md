### Changed

- C API and Python: errors about a field that cannot be written, read or listened to name the node
  type, the field and its access type. Reading an SFNode or MFNode field says to list its children.
- Python: `children()` and `remove()` with a parent and no field, a list entry that is no
  `SceneEdit`, an option argument that is no mapping, and a number argument of another type raise
  `TypeError` with what was expected.
- X3DRC Python client: every class and method has a docstring. `read` and `subscribe` refuse one
  address in place of a list.
- Script messages no longer start with the C++ class name `SaiContext::`.

### Fixed

- In Java, reading an inputOnly field of another node throws `InvalidReadableFieldException`, and
  writing an outputOnly one `InvalidWritableFieldException`; the write did nothing before.
  `isWritable()` agrees. `getNamedNode` throws `InvalidNodeException` for a name inside an Inline.
