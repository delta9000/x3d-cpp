### Changed

- The native wgpu host keeps one vertex and index buffer for equal meshes
  instead of one per placement. Drawing twelve eyes of 15,625 boxes takes
  2.4 ms of CPU time instead of 3.9 ms, and a scene of 10,000 primitives peaks
  at 445 MB instead of 1.7 GB.
