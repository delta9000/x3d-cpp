# GaussianSplats — conformance

_Generated. Levels 1 · 1 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| GaussianSplats | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-GAUSSIAN-SPLATS, V41-QUATERNION | X3DBoundedObject, X3DChildNode |

## Findings

- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **V41-GAUSSIAN-SPLATS** [major/FIXED] — §ISO/IEC 19775-1 v4.1 CD GaussianSplats component: GaussianSplats (new in the 2026-11-08 UOM) parsed and round-tripped with its MFQuaternion orientations, but the render feed did not extract splats and glTF export skipped them.
  - Each placement is a point RenderItem whose MeshData::splats carries scales, orientations, opacities and the spherical harmonics of every complete degree; projectSplats() gives renderers sorted screen-space splats. Bounds, pointer picking (pointerEvents) and glTF KHR_gaussian_splatting export and import are wired, and the CPU and OpenGL example renderers draw the ellipse kernel. LIN_REC709_DISPLAY colours are encoded to sRGB per splat in those renderers rather than after blending.

