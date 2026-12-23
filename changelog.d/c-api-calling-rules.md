### Changed

- The header comments and the wiki state the ownership, threading, callback,
  error and limit rules of every C ABI call. The new
  [calling rules](docs/wiki/reference/c-api/calling-rules.md) page has the
  common ones.

### Fixed

- A session call from `x3d_glb_options.image_handler` returns `X3D_ERR_BUSY`. A
  tick or an extraction made there changed the scene under the glTF writer.
