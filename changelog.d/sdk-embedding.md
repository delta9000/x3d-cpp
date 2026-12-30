### Added

- `x3d_session_set_window_pointer` points at a pixel of the window, so a C host needs no ray of its own. In C++ it is `RuntimeSession::setPointer`.
- `x3d_session_item_path` gives the nodes that a placement comes from. In C++ it is `RuntimeSession::itemPath`.
- The Python binding has `set_surface()`, `set_window_pointer()`, `nav_key()`, `item_path()`, `inline_diagnostics()` and `Mesh.texcoord_sets`.
- The C render feed page says how to draw a frame and shade an item.

### Fixed

- An Inline or EXTERNPROTO whose file does not parse is reported as malformed, with the parser's message and the URL. It was reported like a missing file. The report of a missing file also has the URL when the list has one.
- `x3d_session_find_def` and `x3d_session_find_path` no longer find a node that was removed from the scene.
- `X3D_ERR_TYPE` errors name the field, its type and the type of the value.
