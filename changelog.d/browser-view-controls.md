### Added

- The desktop browser has a View menu: headlight, collision, speed, and a copy of the
  current view as a Viewpoint for the world's file.
- `x3d_session_nav_view_object`, `x3d_session_set_nav_speed` and
  `x3d_session_set_nav_collision` (C ABI minor 13) go to the object under the pointer,
  scale the scene's navigation speed and let the user pass through geometry.

### Changed

- A double click in the desktop browser and the web viewer goes to the object under the
  pointer. It shows the whole world only beside its objects.
