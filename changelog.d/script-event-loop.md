### Fixed

- A Script whose event functions keep adding nodes that send it further events no longer holds one tick forever. The
  event functions of one Script now get one call budget (2 s by default) together in each tick; its other events wait
  for the next tick.
