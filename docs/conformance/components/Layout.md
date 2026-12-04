# Layout — conformance

_Generated. Levels 1,2 · 5 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| Layout | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYOUT, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DLayoutNode |
| LayoutGroup | 1 | ✓ | — | — | GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYOUT, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| LayoutLayer | 1 | ✓ | — | — | LAY-ORDINAL-BASE, LAY-PICK-HIDDEN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYOUT, ROUTE-IO-ALIAS | X3DLayerNode, X3DPickableObject |
| ScreenFontStyle | 2 | ✓ | — | — | LYT-1, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYOUT, ROUTE-IO-ALIAS | X3DFontStyleNode |
| ScreenGroup | 2 | ✓ | — | — | GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-LAYOUT, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |

## Findings

- **LYT-1** [major/FIXED] — §36.4.4: ScreenFontStyle.pointSize ignored — text always renders at size 1.0.
  - Was: readFontStyleParams (TextExtract.hpp) read 'size' which ScreenFontStyle lacks → always 1.0. Fixed by branching on nodeTypeName()==ScreenFontStyle to read 'pointSize'; the reader is now shared with bounds in GeometryBounds.hpp. Tested in text_extract_test.cpp (test_screenfontstyle_pointsize). (sweep 2026-06-25, fixed same day)
- **REQ-LAYOUT** [major/FIXED] — §36.2; 36.4.1-36.4.5: Layout rectangles and screen-relative transforms are absent; ScreenFontStyle.pointSize is treated as a world-space size.
  - Fixed 2026-12-02 (ADR-0081). runtime/scene/LayoutFrames.hpp FrameWalker forms §36 frames in eye space along each path, against the surface the host sets with X3DExecutionContext::setSurface: Layout size/offset in FRACTION and PIXEL units with WORLD inherited from the enclosing layout (FRACTION outermost), align, scaleMode NONE/FRACTION/PIXEL/STRETCH, nested layouts, and viewport regions as new outermost rectangles; LayoutGroup and LayoutLayer apply their layout; a LayoutLayer without a Viewpoint has the default OrthoViewpoint; ScreenGroup makes one unit one pixel at its depth; ScreenFontStyle text is laid out in points and drawn at pixelsPerPoint pixels a point. SceneExtractor and PickSystem share the walker, delta() re-publishes the frames on camera, surface and Layout changes, and pointing sensors under a layout report in their layout frame. The generator now reads the Layout tuple vocabularies (align, offsetUnits, sizeUnits, scaleMode) as token enums; before, every authored value was dropped. ProximitySensor, VisibilitySensor, TransformSensor and LOD under a layout use the layout frame (X3DExecutionContext::frameOf). Covered by layout_test.cpp and tests/test_enums.py.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.

