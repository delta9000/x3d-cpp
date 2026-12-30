### Added

- X3DRC `view.render` answers with a picture of the running scene from any view,
  and with the reasons when it is empty. `pointer.click` presses a node by name
  or a position in such a picture, drags, and names the sensors that took it. The
  policy's `picture` and `pointer` say from which role up.
- MCP tools `x3d_render`, `x3d_click` and `x3d_save`. `x3d_write`, `x3d_edit` and
  `x3d_click` watch fields from before the change, and a click tells what its
  ROUTEs set off. `x3d_save` writes below the folder of `--write-dir` only.
- `scene.export` with `check` tells whether its text loads again.

### Changed

- The MCP tool `x3d_watch` sums up each field; `detail: "changes"` lists all.
- A node that a role may not see answers `not_found`, like one that is not there.

### Fixed

- `x3drc-mcp` starts when its setup is wrong and tells the agent why, and opens a
  dropped connection again.
- X3DRC handles are not issued twice in a world, so one kept over a reconnect
  gives `stale_handle` and never another node.
- X3DRC errors suggest a node with a similar name, the parent that a node belongs
  in, and `addRoute` for text that reaches for nodes of the scene.
