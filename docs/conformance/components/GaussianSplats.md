# GaussianSplats — conformance

_Generated. Levels 1 · 1 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| GaussianSplats | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, V41-GAUSSIAN-SPLATS, V41-QUATERNION, X41-UOM-DRAFT-DIFFS | X3DBoundedObject, X3DChildNode |

## Findings

- **X41-UOM-DRAFT-DIFFS** [minor/OPEN] — §43.3.1: Three 4.1 node bindings, generated from the X3DUOM, differ from the 4.1 draft text: GaussianSplats castShadow and pointerEvents default TRUE (draft 43.3.1: FALSE), InlineGeometry smooth is initializeOnly (draft 9.4.3: inputOutput), and RenderedTexture has no dimensions or update field (draft 18.4.7).
  - Found by the wave 5 scenes GaussianSplats/gaussian-splats, Networking/inline-geometry and Texturing/rendered-texture. The bindings follow the X3DUOM of the 4.1 draft the generator reads; the spec pack's 4.1 draft text is newer in these places. The fix belongs in the generator input once the two sources agree; the scenes hold the affected assertions, and the inline-geometry scene sends no set_smooth until smooth is writable.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **V41-GAUSSIAN-SPLATS** [major/FIXED] — §ISO/IEC 19775-1 v4.1 CD GaussianSplats component: GaussianSplats (new in the 2026-11-08 UOM) parsed and round-tripped with its MFQuaternion orientations, but the render feed did not extract splats and glTF export skipped them.
  - Each placement is a point RenderItem whose MeshData::splats carries scales, orientations, opacities and the spherical harmonics of every complete degree; projectSplats() gives renderers sorted screen-space splats. Bounds, pointer picking (pointerEvents) and glTF KHR_gaussian_splatting export and import are wired, and the CPU and OpenGL example renderers draw the ellipse kernel. LIN_REC709_DISPLAY colours are encoded to sRGB per splat in those renderers rather than after blending.

