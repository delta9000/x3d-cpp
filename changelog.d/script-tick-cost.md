### Changed

- Scripts cost less per tick. The engines no longer read a Script's outputs back after a
  `prepareEvents`, `eventsProcessed` or handler call it does not define, field lists are shared
  instead of copied, and QuickJS converts color, rotation and vector arrays the way it converts
  `MFVec3f`. A Script with 30 fields runs about five times faster, one that keeps a 20,000 element
  array three to five times, and 2,000 small Scripts about a quarter faster.
- An accessor a script puts on its own output field is read only after script code ran, not once
  per tick.
