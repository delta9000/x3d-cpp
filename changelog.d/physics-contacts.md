### Added

- Rigid-body contacts for the host: which CollidableShapes began to touch, touch or parted in the
  last tick, with impulse and approach speed. `PhysicsOptions::reportContacts` and
  `PhysicsSystem::contacts` in C++, `x3d_session_options.report_contacts`,
  `x3d_session_contact_count` and `x3d_session_contact_at` in the C API (7.31), and
  `Session::contacts` in Rust. `Session::follow_body` in Rust keeps a Transform on a RigidBody.
