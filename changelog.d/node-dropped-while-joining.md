### Fixed

- A node that a removal callback takes out of the scene again before it is
  attached stays alive until it is detached. The runtime read it after it was
  destroyed.
