### Fixed

- On Windows, file names outside the system code page work: scene and model
  paths, Inline, EXTERNPROTO and texture urls, glTF buffers and output folders.
  The runtime and the C ABI read and return file names as UTF-8 on every
  platform. An url the system could not spell stopped the load with an
  exception; it now fails like a missing file.
- The `x3d` command takes and prints non-ASCII file names on Windows, and long
  paths where the system allows them. Its messages end in LF, and
  `x3d extract scene.x3d > NUL` no longer reads as writing to a terminal.
- `x3d run` reads scenario numbers such as `fps 2x` the same way on macOS as
  elsewhere, and refuses a directory given as the scenario there.
- Closing the Python X3DRC client on a `wss://` connection always ends its
  reader thread. On macOS it could wait forever.
