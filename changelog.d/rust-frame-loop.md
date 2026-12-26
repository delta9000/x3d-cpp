### Added

- Rust: `Session::find_def`, `field`, `set_field` and `post_event` read and write fields as Rust
  values without allocating, and `body_state` reads a RigidBody.
- Rust: `audio_queue` carries a session's sound to a device's callback without locks.
- The Rust crate finds an installed library through pkg-config when no variable names one.
  `cargo run` and `cargo test` start programs that use it without a run path.
