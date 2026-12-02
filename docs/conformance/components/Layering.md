# Layering — conformance

_Generated. Levels 1 · 3 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| Layer | 1 | ✓ | — | — | LAY-2, LAY-3, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYER, ROUTE-IO-ALIAS | X3DLayerNode, X3DPickableObject |
| LayerSet | 1 | ✓ | — | — | DELTA-LAYERSET-ORDER, LAY-1, LAY-ORDINALS, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYER, ROUTE-IO-ALIAS |  |
| Viewport | 1 | ✓ | — | — | GRP-ADDCHILDREN, LAY-3, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VIEWPORT-CLIP | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DViewportNode |

## Findings

- **LAY-1** [major/CLOSED] — §35.4.2: LayerSet.order render-suppression is inert — unlisted layers render anyway.
  - Closed 2026-09-26: SceneExtractor follows only LayerSet.layers ordinals listed in order (invalid ordinals are ignored). 2026-12-02: ordinals corrected to §35.4.2's numbering (LAY-ORDINALS): 1 is the first layers entry and 0 the content outside the LayerSet. Covered by scene_extractor_layers_test.cpp.
- **LAY-2** [major/CLOSED] — §35.3.1: Layer.pickable is never consulted by PickSystem.
  - Closed 2026-09-26: PickSystem filters candidates through live Layer.pickable values on each query, so cached geometry indexes honor runtime changes. Covered by pick_system_skips_non_pickable_layer_and_hits_layer_behind in pick_system_test.cpp.
- **LAY-3** [major/FIXED] — §35.4.3: Viewport.clipBoundary / Layer.viewport have no render-surface clipping.
  - Fixed 2026-12-02: SceneExtractor composes Layer.viewport, Viewport grouping nodes and LayoutGroup.viewport along each path into RenderItem.viewport (surface fractions; nested regions are fractions of the enclosing one), and layers() carries each layer's region. viewportRegion() turns fractions into the ADR-0035 pixel rectangle and aspect that renderers set as viewport and scissor. A clipBoundary edit replaces the baseline. Covered by scene_extractor_layers_test.cpp.
- **REQ-LAYER** [major/FIXED] — §35.2.3; 35.4.2: Layers share one binding stack per category and one camera; LayerSet.activeLayer does not select navigation.
  - Fixed 2026-12-02. BindingSystem keys its stacks on (layer, category) through X3DExecutionContext::layerOf (runtime/scene/Layering.hpp LayerIndex, rebuilt after topology changes), default-binds the first Viewpoint, NavigationInfo, Background and Fog of each layer, and set_bind stays inside the node's layer. The no-argument bound*() queries and viewMatrix() answer for LayerSet.activeLayer (an ordinal naming no layer falls back to layer 0), so NavigationSystem, head tracking and setViewerWorldPose move only the active layer's camera; viewMatrix(layer) gives every other layer its own camera. SceneExtractor::layers() carries each drawn layer's camera, Background, Fog, NavigationInfo and headlight in LayerSet.order (repeats included); lights illuminate only their own layer; Billboard, LOD, GeoLOD, ProximitySensor, VisibilitySensor and the Sound listener use their own layer's viewer. Picking is per layer: pick(ray, layer), pickPointer() over per-layer pointer rays (setPointerLayerRays, cameraRay) with the topmost hit winning, and undrawn or non-pickable layers never hit. Covered by layer_bindings_test.cpp with the x3d-public HUD test scene (tests/fixtures/layering/hud-layers.x3d).
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-LAYERSET-ORDER** [major/FIXED] — §ISO/IEC 19775-1 35.4.2: LayerSet.order edits replace incremental render membership.
- **LAY-ORDINALS** [major/FIXED] — §35.4.2: LayerSet ordinals were zero-based (0 = first layers entry) and the content outside a LayerSet always rendered.
  - Fixed 2026-12-02. §35.4.2: ordinal values start at 1 for the first layers entry, and nodes not in a layer are layer 0. SceneExtractor now renders root content outside the LayerSet only when order lists 0 (the default order [0] renders only that content), walks each listed layer once, and lists repeats in layers() instead of re-emitting placements. Matches X_ITE and the x3d-public HUD test file (order '1 2'). Covered by scene_extractor_layers_test.cpp.
- **VIEWPORT-CLIP** [minor/FIXED] — §35.4.3: clipBoundary remap-vs-clip semantics undefined; the runtime must define the sub-rect/aspect contract for renderers.
  - Mantis 326. Fixed 2026-12-02 by ADR-0035 (accepted): glViewport (remap) semantics. RenderItem.hpp defines ViewportFractions (clamped to [0,1]; a reversed pair is a zero-area region that draws nothing) and viewportRegion(fractions, W, H) -> ViewportRegion{x,y,width,height,aspect} with x=l*W, y=b*H, w=(r-l)*W, h=(t-b)*H and aspect = w/h from the sub-rectangle. Renderers set viewport and scissor to the rectangle. Covered by scene_extractor_layers_test.cpp. 4.1 - unresolved upstream (Mantis 326); engine contract ahead of spec.

