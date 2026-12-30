### Fixed

- A pointer goes through what a ClipPlane cuts away, and meets the content of a Viewport node or
  LayoutLayer only where it is drawn. Presses, drags, `pick`, `pickAll`, `x3d run`'s `click` and
  X3DRC's `pointer.click` all follow. A C++ host whose picture has another camera or size than
  the context gives it with `PointerState::LayerRay::picture`.
- `x3d extract` lists what the reader discards in the file of an EXTERNPROTO, in `--report`, on stderr and
  for `--fail-on-loss`.
- `x3d extract` prints an EXTERNPROTO problem of an Inlined file once, and no longer slows down with the
  square of the number of nested files that do not load. The message names the Inlined file.
- `x3d validate` gives no "empty view" hint for a shape that a turning Transform swings into view.
