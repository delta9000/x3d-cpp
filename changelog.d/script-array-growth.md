### Fixed

- A Script can fill a new array component by component, as in
  `points[i][0] = x` on an empty `MFVec2f`. It threw a TypeError.
