### Changed

- The web renderer draws a shadow map again only when its light or one of its casters changed, where it
  drew every map in every frame. The native wgpu host keeps its maps while the scene does not change.
