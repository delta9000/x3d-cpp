### Changed

- Particle systems cost less. Animating geometry that no particle system reads
  no longer rebuilds their emitter and boundary meshes, a PolylineEmitter's
  cost per particle no longer grows with its number of segments, steps away
  from a boundary skip its triangles, and `visiblePlacements` no longer expands
  the particles into a mesh. The simulated particles are the same.
