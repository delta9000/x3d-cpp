### Fixed

- Rigid bodies, joints and collision geometry added, removed or edited while a
  scene runs take part in the physics, also in a scene that had no
  RigidBodyCollection at load. Sleeping bodies wake when what holds them
  changes, and CollisionSensors report bodies at rest.
- Extreme or non-finite physics field values are clamped. They could stop the
  program, hang a tick or make every body's pose NaN.
- `CollisionCollection.minBounceSpeed` acts on the engine's contacts.
- Particles no longer escape BoundedPhysicsModel and VolumeEmitter boundaries,
  and a ParticleSystem stays full at low frame rates and after a pause.
