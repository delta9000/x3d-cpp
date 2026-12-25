### Added

- Scripts can set the browser options of ISO/IEC 19775-1 Table 9.2 in the desktop browser:
  `Antialiased`, `Dashboard`, `PrimitiveQuality`, `QualityWhenMoving`, `Shading` and
  `TextureQuality`. The web viewer honours `Antialiased` and `TextureQuality`.
- `PrimitiveQuality` works in every host: the runtime halves or doubles the faces of a
  Sphere, Cone and Cylinder.
- `x3d_wgpu::options::offered` gives a host of the wgpu renderer the options it draws with,
  and `X3DBrowser.browserOptions` names a page's.

### Fixed

- A triangle without normals is lit on the side that faces the viewer in the WebGPU and
  wgpu renderers.
