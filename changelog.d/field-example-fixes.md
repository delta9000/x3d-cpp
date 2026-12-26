### Fixed

- Picks, avatar collision and pick sensors meet the surface that HAnimSegment and HAnimSite displacers draw. They
  met the undisplaced points.
- `HAnimPose.loa` recognises joint names that carry the humanoid's name as a prefix, such as `bob_l_knee`. The pose
  skipped those joints.
- An imported portrait camera with an animated field of view starts at its still view. The animation used the
  vertical angle where `fieldOfView` is the smaller side's.
- X3D 4.1 documents get the node checks of 4.0: interpolator key counts, bounding box sizes, `Anchor` parameters,
  root nodes and the rest. They were skipped, so a file can report errors it did not before.
- `Convolver.bufferNormalization()` no longer depends on whether `buffer` or `normalize` was set first.
- `PickResult::budgetExceeded` is set when a mesh over the pick mesh limit was left out.
- `NameAllocator` cleans its fallback name too. A fallback such as `Scope A` came back with its space.
- An event queued for a node that a Script or listener has since dropped is discarded. Editing a child list in the same
  cascade could deliver it to freed memory.
