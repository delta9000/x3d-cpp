### Changed

- Animated characters cost less CPU time, with bit-identical results. Skinning
  on the CPU (`deformedMesh`, `x3d_session_item_deformed_mesh`) takes about 30%
  less time for detailed characters, the pose data for GPU skinning
  (`skinFrame`, `x3d_session_item_skin_pose`) up to 45% less, and collecting
  the changes of a crowd about a third less. Displacers whose weight is zero are
  skipped.
