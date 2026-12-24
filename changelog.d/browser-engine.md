### Added

- The desktop browser stops a load with Esc, shows how much of it has arrived, and
  loads an opened file again when it changes, with the view kept.
- It takes gamepads and touch: one finger drags, two pan and zoom. It now needs libudev.
- A world that does not respond can be closed or replaced while the window stays usable,
  and a lost graphics device is replaced without losing the world.
- `Document::with_cancel` in the `x3d` Rust crate lets a `Cancel` govern a session made
  from an imported document.

### Fixed

- In the desktop browser, fetches of a world that was left go on no longer, a tap on a
  sensor counts as a click, a world opened after one that failed is drawn, and what a
  world fetches from the web is bounded.
