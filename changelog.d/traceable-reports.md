### Added

- A Script's log names an output field whose second value in one timestamp was not sent, and says how to
  send the last one. The standard allows one event per field and timestamp, so the value is still dropped.
- `scene.describe` (and `x3d_describe`) gives editors `boundsEach`, the world box of each place of a
  reused node.

### Changed

- Messages about a geometry node without a DEF say what it is in: `(in DEF 'Vase', line 20)` or
  `(in PROTO 'Lamp', line 8)`.
- **Breaking:** `x3d sim`, `x3d run` and the scene suite name the parts of a PROTO instance
  `Left/Glow` or `Left/Material#0`, and the content of an Inline `Room::Door`, where they had names such
  as `Material#35`. They also trace the sensors and Scripts in a PROTO body.
- **Breaking:** `bounds` in `scene.describe` is the box around all places of a reused node. It was the
  box of the first.
