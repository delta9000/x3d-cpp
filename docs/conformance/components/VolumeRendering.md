# VolumeRendering — conformance

_Generated. Levels 1,2,3 · 13 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| BlendedVolumeStyle | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| BoundaryEnhancementVolumeStyle | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| CartoonVolumeStyle | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| ComposedVolumeStyle | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| EdgeEnhancementVolumeStyle | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| IsoSurfaceVolumeData | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, VOL-1 | X3DBoundedObject, X3DChildNode, X3DVolumeDataNode |
| OpacityMapVolumeStyle | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| ProjectionVolumeStyle | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DVolumeRenderStyleNode |
| SegmentedVolumeData | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, VOL-1 | X3DBoundedObject, X3DChildNode, X3DVolumeDataNode |
| ShadedVolumeStyle | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| SilhouetteEnhancementVolumeStyle | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| ToneMappedVolumeStyle | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VOL-1 | X3DComposableVolumeRenderStyleNode, X3DVolumeRenderStyleNode |
| VolumeData | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, VOL-1 | X3DBoundedObject, X3DChildNode, X3DVolumeDataNode |

## Findings

- **VOL-1** [major/FIXED] — §41.4.1-41.4.13: Volume rendering: each volume data placement is a box RenderItem carrying a VolumeDesc (data, resolved textures, full style tree); traceVolume evaluates every style; both example renderers ray-march volumes.
  - WIRED (2026-12-03): SceneExtractor emits VolumeData, IsoSurfaceVolumeData and SegmentedVolumeData as their own placements (mesh = box of dimensions) with RenderItem::volume (Volume.hpp VolumeDesc): kind, dimensions, voxels, gradients, segmentIdentifiers, every texture as a resolved TextureRef, contourStepSize, surfaceTolerance, surfaceValues, segmentEnabled, and the style tree (all ten styles with every field, enabled, surfaceNormals, ShadedVolumeStyle material). Field edits refresh the descriptor; textures still loading are re-read. Bounds and pointer picking use the box; glTF export skips volumes (skippedVolumes). VolumeTrace.hpp traceVolume is the reference evaluator: front-to-back compositing with opacity correction, iso-surfaces (contour steps, style order, surfaceTolerance), segments (enabled, per-segment styles and projection), MAX/MIN/AVERAGE and LMIP projection, OpacityMap transfer functions (2D or 3D; NULL alpha ramp), BoundaryEnhancement, Cartoon (HSV steps, back faces not drawn), Composed, EdgeEnhancement, SilhouetteEnhancement, Shaded (lit with attenuation, spot and radius, shadows, material or voxel colour), ToneMapped and Blended (all weight functions). Open points of the spec are fixed choices documented in extract-volume.md (scalar = first component, normal = -gradient, local lighting frame, isotropic phase function since the node has no asymmetry field). cpu_raster draws volumes with traceVolume per pixel and the GL PoC with volume.frag (limits listed in extract-volume.md), both stopping rays at the scene depth. Tests: volume_render_test (doctest), cpu_raster volume_render_test, poc volume_gl_test.py.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.

