### Fixed

- Lights, projectors, EnvironmentLights and LocalFogs below an LOD or a
  Billboard use the viewer of their own layer. They used the navigation layer's
  viewer, so a light of an undrawn LOD level could light another level.
- Lights, projectors, EnvironmentLights and LocalFogs inside a LayoutLayer,
  LayoutGroup or ScreenGroup are placed and scaled with the content beside them.
- A LocalFog below a Billboard turns with it without an indexed view.
- A texture projector or EnvironmentLight reaches only items of its own layer in
  `projectorApplies()`, `environmentLightApplies()`,
  `x3d_projectors_for_item()` and `x3d_environment_lights_for_item()`.
- A skin whose coordinates, joints or displacers change while a Switch or LOD
  hides its humanoid is current when the humanoid is shown again.
- An externally resolved mesh that becomes empty and returns has the light
  indices of that moment.
