### Fixed

- `scene.describe` was slow for a node that many nodes of a StaticGroup reuse: seconds for a few hundred
  parents. The time now grows with the size of what is above the node there too.
