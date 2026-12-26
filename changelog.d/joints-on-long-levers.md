### Fixed

- A small body on a long joint no longer flies apart. At the default physics settings a 1 kg ball
  swinging on a 4 m BallJoint reached 100,000 m/s instead of 4.9 m/s, and hinge, slider and
  universal joints failed the same way. Each joint now solves all the directions it holds together.
- A spinning wheel on a DoubleAxisHingeJoint with no body1 now respects the steering limits
  and keeps its suspension along the world's axis1.
- Four horizontal 4 m links on vertical hinges now stay level under gravity. The tip used to
  drop almost 10 m in six seconds. Solving adjacent joints together also prevents a sudden
  gain in speed when only some of the joints soften. The same fix covers compact branches
  and loops.
- Long rigid loops hold their shape more accurately under load. Closely spaced hinges
  no longer stretch a soft support enough to launch a swinging chain.
- Sliding and spinning spheres now correct floor penetration through their centres.
  This prevents a false turn that could pull a long hinge apart on impact.

### Changed

- `constantForceMix` softens a joint only when its spring is no stiffer than the physics step can
  follow, the rule contacts already had. With the default 0.0001, joints between bodies under 133 kg
  are rigid; they used to give by a few hundredths of a millimetre under a 1 kg load.
