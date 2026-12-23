---
title: "Layout"
summary: "How the SDK places §36 Layout content: Layout rectangles in FRACTION and PIXEL units, LayoutGroup, LayoutLayer, ScreenGroup and ScreenFontStyle, in the render feed and in picking."
tags: [subsystem, layout, layering, extract, picking, text]
updated: 2026-12-12
related:
  - layering.md
  - extract-text.md
  - system-pointing.md
  - ../../explanation/decisions/0081-layout-frames.md
---

# Layout

## Purpose

The Layout component (ISO/IEC 19775-1 §36) places content relative to the screen:
heads-up displays, buttons pinned to a corner, labels of constant size. The SDK turns
each screen-relative node into a world frame for the current camera and surface, so a
renderer draws `RenderItem.worldTransform` as usual and the pick, the render feed and
pointing-sensor outputs agree. See [ADR-0081](../../explanation/decisions/0081-layout-frames.md).

## Behavior

| Node | Rule | What the SDK does |
|---|---|---|
| Surface | §36.2.2 PIXEL | The host calls `X3DExecutionContext::setSurface({width, height, pixelsPerPoint})`, or `x3d_session_set_surface` through the C ABI. A region's pixel size is the surface times its composed viewport fractions. Default 800 x 600, 96/72 pixels a point. |
| Layout | §36.4.1 `size`, `sizeUnits` | The rectangle is `size` times the parent rectangle (FRACTION) or times one pixel (PIXEL). The outermost parent is the viewport region. |
| Layout | §36.4.1 `align` | LEFT/RIGHT and BOTTOM/TOP move the rectangle to that edge of the parent; CENTER keeps it centred. A missing vertical value is CENTER. |
| Layout | §36.4.1 `offset`, `offsetUnits` | The rectangle moves by `offset` times the parent (FRACTION) or pixels (PIXEL). |
| Layout | §36.4.1 WORLD units | WORLD takes the enclosing layout's unit; the outermost layout's WORLD is FRACTION. |
| Layout | §36.4.1 `scaleMode` | FRACTION: one unit spans the rectangle. PIXEL: one unit is one pixel. NONE keeps the enclosing scale (the outermost layout's NONE is FRACTION). STRETCH takes the other axis's scale; both STRETCH take the larger rectangle side. |
| Layout | §36.4.1 one value | One value of `offset`, `size`, `offsetUnits`, `sizeUnits` or `scaleMode` applies to both axes. |
| LayoutGroup | §36.4.2 | Lays its children out with its `layout`, inside its `viewport` region if it has one. A viewport region starts a new outermost rectangle. |
| LayoutLayer | §36.4.3 | A layer whose children are laid out with its `layout` and clipped to its layout rectangle (`RenderItem.clip`, mapped by `clipRegion()`). Without a bound Viewpoint it is seen through the default OrthoViewpoint (position `0 0 10`, `fieldOfView -1 -1 1 1`). |
| ScreenGroup | §36.4.4 | One unit is one pixel at the group's depth, keeping its origin and orientation, so its children keep their size on screen as the camera moves. |
| ScreenFontStyle | §36.4.5 | Text is laid out in points (`pointSize`), and its Shape's frame makes one point `pixelsPerPoint` pixels on screen. |
| Updates | — | Camera, surface and Layout field changes re-publish the frames of the affected items in `delta()`. |
| View-dependent nodes | §36.2 | ProximitySensor, VisibilitySensor, TransformSensor and LOD under a layout use the layout frame. |
| Lights and fogs | §36.2 | Lights, texture projectors, EnvironmentLights, LocalFogs and ClipPlanes under a layout use the layout frame, scale included. |
| Picking | §36.2 | `PickSystem` forms the same frames, so a pick through a pixel hits what is drawn there. A pointing sensor under a layout reports `hitPoint_changed` and drag outputs in its layout frame. |

Frames are formed in eye space: the node's eye-space origin and orientation are kept
and its scale and offset replaced. A perspective camera's metres per pixel are taken at
the node's depth. An orthographic camera uses its widened `fieldOfView` box.
For [indexed host views](system-viewdependent.md#multiple-views) with pixel
dimensions, both axes use the wall projection and the current viewport size.
Indexed picks use the same frames, kept until the camera, the surface or a layout
node changes ([Lazy pick index](system-pointing.md#lazy-pick-index)).

ProximitySensor, VisibilitySensor, TransformSensor and LOD under a layout measure the
viewer in the same screen-relative frame (`X3DExecutionContext::frameOf`).

Layout validates authored fields and uses the active projection to anchor
placements. For nested WORLD units, each size and offset axis inherits the
nearest explicit unit on that field and axis, with FRACTION as the fallback.

## Key files

| File | Role |
|---|---|
| `runtime/scene/LayoutFrames.hpp` | `Surface`, `LayoutParams`, `FrameWalker`, `outermostRectangle()`, `isLayoutFrame()`, `isScreenText()` |
| `runtime/events/X3DExecutionContext.hpp` | `setSurface()`, `cameraOf(layer)`, the LayoutLayer default camera, `worldOf(node, path)` |
| `runtime/extract/SceneExtractor.cpp` | `placementFrame()` and `worldAlongPath()` compute layout frames during traversal and delta updates |
| `runtime/extract/RenderPlacement.hpp` | `RenderItem::viewport` and `RenderItem::clip` give the surface regions for each placement |
| `runtime/scene/PickSystem.cpp` | Layout frames for view-dependent placements |
| `src/x3d_cpp_gen/model/enums.py` | Tuple vocabularies (`align`, units, `scaleMode`) generate token enums |

## Interfaces and seams

```cpp
// runtime/scene/LayoutFrames.hpp
struct Surface { int width = 800, height = 600; float pixelsPerPoint = 96.0f / 72.0f; };

// runtime/events/X3DExecutionContext.hpp
void setSurface(const layout::Surface &);
extract::CameraDesc cameraOf(const X3DNode *layer, std::size_t view = 0) const;
Mat4 worldOf(const X3DNode *node, const extract::PathKey &viaPath) const;
Mat4 frameOf(const X3DNode *node) const;  // first-path frame with layout frames
```

## How it is tested

- `x3d_extract_tests`, `layout_test.cpp`: the LayoutLayer camera, PIXEL and FRACTION
  sizes, align, offsets, nested layouts and WORLD inheritance, STRETCH,
  `LayoutGroup.viewport`, `LayoutLayer` clipping (`RenderItem.clip`,
  `clipRegion()`, `intersect()`), surface changes through `delta()`, ScreenGroup
  under a moving camera, ScreenFontStyle, a HUD button picked by pixel with its
  TouchSensor frame, a ProximitySensor sized in HUD pixels, and lights, projectors
  and fogs in the frame of the content beside them.
- `tests/test_enums.py`: tuple vocabularies generate token enums.

## Related specs and ADRs

- [ADR-0081: Layout frames](../../explanation/decisions/0081-layout-frames.md)
- [ADR-0035: Viewport.clipBoundary remap semantics](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md)
- [Layering](layering.md)
- [Text extraction](extract-text.md)
