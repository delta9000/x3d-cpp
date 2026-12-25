### Fixed

- A small body on a long joint no longer flies apart. At the default physics settings a 1 kg ball
  swinging on a 4 m BallJoint reached 100,000 m/s instead of 4.9 m/s, and hinge, slider and
  universal joints failed the same way. Each joint now solves all the directions it holds together.
- A spinning wheel on a DoubleAxisHingeJoint with no body1 now respects the steering limits
  and keeps its suspension along the world's axis1.
- A chain of four horizontal 4 m hinges under gravity no longer gains energy from the gap
  between anchors. Long chains can still stretch and some combinations can still gain energy.

### Changed

- `constantForceMix` softens a joint only when its spring is no stiffer than the physics step can
  follow, the rule contacts already had. With the default 0.0001, joints between bodies under 133 kg
  are rigid; they used to give by a few hundredths of a millimetre under a 1 kg load.
