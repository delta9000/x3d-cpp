### Changed

- Scenes with many `Text` nodes or many lights start much faster: the first tick no longer grows with
  the square of the number of `Text` nodes (2,500 labels: 752 ms to 30 ms), and the first snapshot no
  longer tests every light against every shape (2,000 lights and shapes: 605 ms to 30 ms). Every later
  field write in a scene with `Text` is cheaper too.
