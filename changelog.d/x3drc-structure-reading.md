### Added

- X3DRC 0.2: an editor client reads the scene's structure with `scene.tree`,
  `scene.routes` and `scene.export`, learns where a node stands and how large it
  is from `scene.describe`, and is told which parents changed with
  `events.structure`. The Python client, the MCP adapter (`x3d_tree`,
  `x3d_routes`, `x3d_export`) and the browser console use them. Clients that
  speak 0.1 work as before.
- `RuntimeSession::writeScene` gives a running scene as text that loads back into
  the same scene, with the edits, writes and ROUTEs since it loaded.
  `RuntimeSession::authored` reads its tree, places and ROUTEs.

### Changed

- An X3DRC server names its world with a random id, and closes connections with
  code 4010 when the world ends, so a client can tell a reload from a crash. The
  id was `w-1` for every world.
- A session forgets the handles of nodes that are gone instead of keeping them for
  as long as it lives.
