### Added

- The [desktop browser](docs/wiki/reference/desktop-browser.md#saving-a-copy) saves a
  copy of a world with Ctrl+S, in any encoding and with the files it uses.
- `WriterOptions::mapUrl` changes the urls of a document while it is written. C hosts
  reach it, `significantDigits` and VRML97 through `x3d_doc_write_with` (C ABI minor 16).

### Fixed

- The desktop browser looked for the images, sounds and links of an Inline from another
  folder one folder too high.
- `parseDocument` and `x3d_doc_load_memory` read gzip input, so the desktop browser opens
  `.x3dz`, `.x3dvz` and `.wrz` files.
