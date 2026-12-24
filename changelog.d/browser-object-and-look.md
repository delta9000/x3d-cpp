### Added

- Scripts have `Browser.description`, `changeViewpoint`, the rendering and browser
  properties and the browser options of ISO/IEC 19775-1 Table 9.2. The host reads and sets
  them through `BrowserState`, the C ABI (minor 10) and the `x3d` crate.
- `ScriptOptions::tickBudget` (C: `script_tick_budget_ms`) limits the time all Scripts
  together take from one tick. The rest of their work waits for the next.
- `NavigationSystem::setLook` (C: `x3d_session_nav_look`) turns the view by a gamepad stick,
  and `x3d_session_change_viewpoint` goes to the first, last, next or previous viewpoint.
- A resolver can tell an `autoRefresh` from a repeated request: `extract::RefreshScope`, C
  `x3d_resource_reply_refresh`. The desktop browser and the web viewer fetch again.
- `x3d_session_pointer_target` gives a sensor's description, not only an Anchor's.

### Changed

- FLY and WALK slide along a wall instead of stopping at it.
- Home and End in the web viewer go to the first and last viewpoint (§G.2). A double click
  still shows the whole world.
- The `x3d` crate's `Resolver` takes a `ResourceRequest`.
