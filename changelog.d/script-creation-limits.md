### Changed

- A Script's limits on `createX3DFromString` calls (4,096) and on their source
  text (16 MiB) now count per tick. They counted over the whole session, so a
  Script that added something once a second stopped for good after 68 minutes.
  The text also counts toward the Scripts' 512 MiB of host memory while the
  nodes made from it are held.

### Performance

- A Script that has created thousands of nodes no longer searches them oldest
  first when it writes to a new one.
