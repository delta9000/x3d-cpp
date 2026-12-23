### Added

- `DisOptions::maxNewEntities` (default 16) limits the entities a
  DISEntityManager creates in one tick. The rest wait for later ticks.

### Fixed

- The content of an Inline removed from a running scene is freed once nothing
  else holds the Inline. It stayed in memory until the session ended, so a scene whose
  entities came and went slowed down without limit.
- PDUs for entities that no node reads no longer fill the DIS buffer or push out the
  scene's own PDUs.
- Huge finite locations and velocities in a PDU no longer become infinity in a
  transform. Distances clamp to 10¹² m and rates to 10⁹.
- A DISEntityManager keeps an entity that is removed and heard again between two
  reads, and no longer loses entities heard during a tick.
- The UDP backend keeps all records of an Entity State with 128 or more
  articulation parameters, and reads Signal lengths above 32767.
