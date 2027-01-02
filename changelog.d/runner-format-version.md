### Added

- The output of `x3d run` and `x3d_scene_run` starts with `format`, the version of the
  [runner format](docs/wiki/reference/scene-suite.md#runner-format-version), now 1. `spec_oracle.py`,
  `scene_suite.py` and `scene_relations.py` stop with one error at a runner that declares another
  version. A runner that declares none is taken to speak format 1.
