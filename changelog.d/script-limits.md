### Fixed

- The time budget of a Script call covers the engine's built-in functions, in
  QuickJS and Duktape. One call such as `[].indexOf.call({length: 9e15}, 1)`, or a
  loop of searches, sorts or BigInt products on large values, froze the host.
- What Scripts make the host hold is capped at 512 MiB for the scene:
  field values they write, nodes they create, DEF, IMPORT, EXPORT and `<meta>` names.
  A small Script could take several gigabytes in one call. Set the
  cap with `ScriptSystem::setNativeMemoryLimit`.
- One MFString a Script writes holds at most 64 MiB of text, and one queued
  `loadURL`, `createX3DFromURL` or `replaceWorld` request at most 1 MiB.
- `==` and `!=` compare a long string built by concatenation (over 8192
  characters) by its text. QuickJS answered that it never equals the same text.
