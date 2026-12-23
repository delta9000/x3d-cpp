### Fixed

- Joints between bodies very far apart, and collision shapes very far from their
  body, no longer stop a debug build on a Jolt check or make poses NaN.
- A moving body with `mass` 0 or less and a triangle surface as its shape gets
  the mass of the solid box around it, instead of stopping a debug build.
- A ParticleSystem with up to a million particles catches up after a pause in a
  bounded number of steps instead of stalling the tick.
- ColorInterpolator keys past the float range and EspduTransform change
  indicators at the integer limit no longer cause undefined behaviour.
