### Added

- A how-to for editing and saving a running scene over X3DRC, from Python or with plain JSON messages.

### Changed

- X3DRC refusals of an edit say what to correct: which field a node type goes into when the parent has
  none, how to name one of several places, which role `update.structure` and `update.submit` need, and the
  first problem in a text that has several. The line of a syntax error is the line where it stands.
- `x3drc-mcp` gives kind `invalid_arguments` to bad arguments that only the server can find, and tells an
  editor when the policy allows no edits.
- `x3drc-serve` checks `--listen` before it loads the scene and exits with 2 when it is malformed, as for
  other bad options.
