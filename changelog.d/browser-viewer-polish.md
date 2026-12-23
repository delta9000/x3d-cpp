### Added

- `x3d view` has a navigation mode picker and a list of controls, reports
  textures, Inlines and Scripts that did not load, and follows Anchors to other
  worlds. `<x3d-viewer>` has a list of controls and a full screen button.
- Enter and Backspace reach StringSensor in the browser.

### Fixed

- Pointing sensors in a LayerSet scene pick with their own layer's camera and
  viewport in the browser; every layer used the navigation layer's before.
- The viewer pages say what they are loading and what failed. A runtime or
  tileset that did not load left "Loading…" up.
- A save that does not parse no longer covers the running world in `x3d view`.
- On a phone the `x3d view` editor no longer covers the button that closes it.
- When two loads overlap in the browser, the latest wins.
- Ctrl+S, Alt+Left and other browser shortcuts work while the viewer has focus,
  and a key held while it loses focus is released.
