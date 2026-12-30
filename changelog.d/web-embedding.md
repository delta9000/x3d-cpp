### Added

- The browser viewer simulates rigid bodies: its WebAssembly runtime includes Jolt. The download grows by 0.4 MB
  gzipped.
- The browser viewer is a download, `x3d-viewer.zip`, and "Put a world on your own web page" shows how to embed
  and test it.
- `<x3d-viewer>`: `capture()` returns a PNG of the world, and `scroll="page"` leaves the wheel and vertical swipes to
  the page.
- Page scripts can `set()` enumerated fields, such as `alphaMode`, in the browser viewer.

### Fixed

- Browser viewer: clicks and animation no longer wait while the GPU is behind with its frames.
- Browser viewer: a page on plain http is told to use https, not to change browser.
