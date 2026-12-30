### Fixed

- `x3d validate` and the other file loads report an Inline or EXTERNPROTO inside an Inlined file whose url is missing or does not parse. Only those of the opened file were reported.
- The `x3d` tool also reports duplicate DEF names and content beyond the profile in Inlined files, as `parseFile` did. `x3d validate` exits 3 for a file whose only problems are in the files it loads.
- A session's first tick no longer repeats a failure of a nested Inline that the load had reported.
