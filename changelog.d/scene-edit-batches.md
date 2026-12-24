### Added

- `RuntimeSession::editScene` makes several edits of a running scene as one
  change or not at all, and moves nodes without restarting their clocks or
  unbinding their viewpoints. `RuntimeSession::placements` lists where a node
  stands. In C it is `x3d_session_edit` (C ABI minor 21), in Python
  `Session.edit()`.

### Changed

- An edit of a long child list checks the nodes that arrive and not everything
  below the ones that stay. Inserting into a Group of 10,000 children takes 3 ms
  instead of 24 ms.
