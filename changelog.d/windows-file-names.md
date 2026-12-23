### Fixed

- On Windows, file names outside the system code page work: scene and model
  paths, Inline, EXTERNPROTO and texture urls, glTF buffers and output folders.
  The runtime and the C ABI read and return file names as UTF-8 on every
  platform. An url the system could not spell stopped the load with an
  exception; it now fails like a missing file.
- The `x3d` command takes and prints non-ASCII file names on Windows, and long
  paths where the system allows them.
