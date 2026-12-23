### Security

- An Anchor or a Script's `Browser.loadURL` with a `javascript:` url and
  `target=_self` ran that code in the page showing `<x3d-viewer>` or `x3d view`.
  The viewers now follow `http:` and `https:` urls only. A page that handles the
  `anchor` or `loadurl` event itself must check the url scheme before opening it.
- The OpenGL example renderer read any file a scene named, such as
  `/etc/passwd` or `../x.png`, for textures, fonts and movies. It now stays in
  the scene's folder, as the CPU rasterizer does.

### Changed

- The local-file resolvers (`makeFileResolver`, `makeFileDocumentResolver`,
  `makeFileResourceResolver`) refuse files over 256 MiB unless given a larger
  `maxBytes`. They used to read a file of any size.

### Fixed

- An Inline or EXTERNPROTO url naming a named pipe no longer blocks the load.
- `meshInlineResolver` applies the session's `parseLimits` to documents loaded
  after the parse; it used the defaults.
