### Added

- `x3d validate` hints at a Viewpoint whose `centerOfRotation` is far from every shape, such as a model
  far from the origin whose file leaves the field out: turning the view swung the scene out of it.
- `NavigationSystem::setOrbitScene` and `x3d_session_set_nav_orbit_scene` (C, minor 36) turn such a
  view about the centre of the scene. `Session::set_orbit_scene` is the call in Rust.

### Changed

- The browser and the web viewer turn a view without a `centerOfRotation` about the centre of the
  scene. The browser's View menu and `X3DBrowser.orbitScene` turn it off. The runtime's own default
  stays the origin.
