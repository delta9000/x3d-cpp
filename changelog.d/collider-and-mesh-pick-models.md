### Added

- Spec models for a body's `inertia`, `massDensityModel`, `centerOfMass` and
  `fixed` changed at run time, bodies and joints that join or leave a
  RigidBodyCollection, DoubleAxisHingeJoint suspension, where nested
  collidables lie and what switches them off, TouchSensor and LinePickSensor
  on polygonal geometry, BufferAudioSource loop fields changed during
  playback, WaveShaper oversampling and the DynamicsCompressor `knee`.

### Fixed

- A SliderJoint no longer lets a body far from the origin, or from `body1`,
  swing off its axis.
