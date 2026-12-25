### Fixed

- An InlineGeometry removed from a running scene now frees its loaded geometry. It stayed in
  memory until the session ended, and changing the InlineGeometry's `url` afterwards could write
  to a Shape that no longer existed.
- A Script in a PROTO body that removes its own instance from `initialize()`, an event function
  or a new program no longer makes the runtime read freed memory.
- `addChildren` or `removeChildren` sent to a node outside the scene that nothing else holds no
  longer makes the runtime read freed memory.
