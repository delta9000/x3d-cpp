### Fixed

- Saving a running world could write a PROTO instance in place of an unrelated node, and lose
  that node's content, after an instance from the loaded file or an Inline was removed.
