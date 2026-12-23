### Fixed

- A PROTO instance taken out of a running scene now takes the unrendered nodes
  of its body along. Its Scripts, sensors and other hidden nodes kept running,
  and every instance that came and went made each later tick slower. They start
  again when the instance is put back.
- A removed PROTO instance that nothing refers to any more is now freed. It was
  kept until the session ended.
- Content added to a running scene and removed again (`createNodes`,
  `createX3DFromString`, a C host's edits) no longer leaves its nodes'
  memory behind for the rest of the session. It was 5 to 10 KB for a small
  scene, each time.
- A Script that keeps meeting new nodes no longer keeps the memory of the ones
  that are gone.
