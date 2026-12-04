# Layering — conformance

_Generated. Levels 1 · 3 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| Layer | 1 | ✓ | — | — | LAY-2, LAY-3, LAY-ORDINAL-BASE, LAY-PICK-HIDDEN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYER, ROUTE-IO-ALIAS | X3DLayerNode, X3DPickableObject |
| LayerSet | 1 | ✓ | — | — | DELTA-LAYERSET-ORDER, LAY-1, LAY-ORDINAL-BASE, LAY-ORDINALS, LAY-PICK-HIDDEN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYER, ROUTE-IO-ALIAS |  |
| Viewport | 1 | ✓ | — | — | GRP-ADDCHILDREN, LAY-3, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, VIEWPORT-CLIP | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DViewportNode |

## Findings

- **LAY-ORDINAL-BASE** [major/OPEN] — §35.4.2: Layer ordinals follow the X3D 3.3 numbering (1 is the first layers entry, 0 the content outside the LayerSet); the 4.0 text of 35.4.2 starts ordinals at 0 for the first entry.
  - ISO/IEC 19775-1:2013 35.4.2 says ordinals start with the numeral 1, the 2023 edition and the 4.1 draft say 0, and both say nodes outside a layer are the first nodes in layer 0. Under the 4.0 wording the default order [0] draws the first layer together with the loose nodes; the runtime draws only the loose nodes and needs order "0 1" for the same picture, as X_ITE does (LAY-ORDINALS). Scenes written to the 4.0 wording therefore show one layer less or a different one. Kept deliberately (2026-12-03): the runtime stays with the 2013 numbering that X_ITE and existing content use. Held by tests/scenes/Layering/layer, Layering/layer-set, Layout/layout-group, Layout/layout-layer and Layout/hidden-hierarchy-accepts-three-dimensional-content.
- **LAY-1** [major/CLOSED] — §35.4.2: LayerSet.order render-suppression is inert — unlisted layers render anyway.
  - Closed 2026-09-26: SceneExtractor follows only LayerSet.layers ordinals listed in order (invalid ordinals are ignored). 2026-12-02: ordinals corrected to §35.4.2's numbering (LAY-ORDINALS): 1 is the first layers entry and 0 the content outside the LayerSet. Covered by scene_extractor_layers_test.cpp.
- **LAY-2** [major/CLOSED] — §35.3.1: Layer.pickable is never consulted by PickSystem.
  - Closed 2026-09-26: PickSystem filters candidates through live Layer.pickable values on each query, so cached geometry indexes honor runtime changes. Covered by pick_system_skips_non_pickable_layer_and_hits_layer_behind in pick_system_test.cpp.
- **LAY-3** [major/FIXED] — §35.4.3: Viewport.clipBoundary / Layer.viewport have no render-surface clipping.
  - Fixed 2026-12-02: SceneExtractor composes Layer.viewport, Viewport grouping nodes and LayoutGroup.viewport along each path into RenderItem.viewport (surface fractions; nested regions are fractions of the enclosing one), and layers() carries each layer's region. viewportRegion() turns fractions into the ADR-0035 pixel rectangle and aspect that renderers set as viewport and scissor. A clipBoundary edit replaces the baseline. Covered by scene_extractor_layers_test.cpp.
- **REQ-LAYER** [major/FIXED] — §35.2.3; 35.4.2: Each layer has independent bindable stacks and a camera. LayerSet.activeLayer selects navigation.
  - BindingSystem binds the first Viewpoint, NavigationInfo, Background and Fog in each layer and handles set_bind in that layer. Lights, view-dependent nodes and the sound listener use their layer's frame. Both example renderers composite LayerSet.order with a depth clear per viewport and retain the accumulated color under a layer without a Background. The OpenGL host tests pointer bearings in reverse draw order within the pickable layer viewports and camera clip distances. Evidence includes layer_bindings_test.cpp, layer_compositing_test.cpp and layer_compositing_gl_test.py.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-LAYERSET-ORDER** [major/FIXED] — §ISO/IEC 19775-1 35.4.2: LayerSet.order edits replace incremental render membership.
- **LAY-ORDINALS** [major/FIXED] — §35.4.2: LayerSet ordinals were zero-based (0 = first layers entry) and the content outside a LayerSet always rendered.
  - Fixed 2026-12-02. §35.4.2 of the 2013 edition: ordinal values start at 1 for the first layers entry, and nodes not in a layer are layer 0. The 2023 edition starts at 0 (LAY-ORDINAL-BASE). SceneExtractor now renders root content outside the LayerSet only when order lists 0 (the default order [0] renders only that content), walks each listed layer once, and lists repeats in layers() instead of re-emitting placements. Matches X_ITE and the x3d-public HUD test file (order '1 2'). Covered by scene_extractor_layers_test.cpp.
- **LAY-PICK-HIDDEN** [major/FIXED] — §35.4.2: A layer with visible FALSE took no part in picking; 35.4.2 says picking by the pickable field occurs even if the layer is not visible.
  - PickSystem admits every layer listed in order and pickable (layering::listed). Tests: pick_system_test.cpp, tests/scenes/Layering/layer.
- **VIEWPORT-CLIP** [minor/FIXED] — §35.4.3: clipBoundary remap-vs-clip semantics undefined; the runtime must define the sub-rect/aspect contract for renderers.
  - Mantis 326. Fixed 2026-12-02 by ADR-0035 (accepted): glViewport (remap) semantics. RenderItem.hpp defines ViewportFractions (clamped to [0,1]; a reversed pair is a zero-area region that draws nothing) and viewportRegion(fractions, W, H) -> ViewportRegion{x,y,width,height,aspect} with x=l*W, y=b*H, w=(r-l)*W, h=(t-b)*H and aspect = w/h from the sub-rectangle. Renderers set viewport and scissor to the rectangle. Covered by scene_extractor_layers_test.cpp. 4.1 - unresolved upstream (Mantis 326); engine contract ahead of spec.

