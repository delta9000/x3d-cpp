### Changed

- The WebGPU example viewer batches opaque casters within each shadow face and
  repeated triangle placements during sample-accurate rendering. It skips empty
  light maps and reports surface and shadow draw counts in `view.drawStats`.
