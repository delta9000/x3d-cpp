### Changed

- NURBS patches build 3 to 7 times faster and trimmed surfaces about twice as
  fast. IndexedFaceSets with `convex` FALSE and creased Extrusions build in
  about three quarters of the time. Where a surface has collapsed to a line or
  a point, and so has no normal of its own, the normal chosen can differ from
  earlier versions.
