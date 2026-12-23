### Added

- C ABI minor 6: `x3d_session_projected_light_revisions` (C++:
  `SceneExtractor::projectedLightRevisions`) says whether TextureProjectors or
  EnvironmentLights changed, without copying their images.

### Changed

- The browser renderer and the native wgpu host find projector shadows through
  a tree of the casters instead of testing every triangle per fragment. A moved
  projector or a dimmed EnvironmentLight no longer rebuilds the native host's
  retained targets.
