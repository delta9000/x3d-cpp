---
title: "ADR-0081: Layout frames are formed in eye space against a host-set surface"
summary: Layout and screen-sized nodes are measured in eye space against a surface size the host sets, by one walker shared with picking.
tags: [adr, layout, layering, extract, picking]
updated: 2026-12-23
related:
  - 0035-viewport-clipboundary-glviewport.md
  - ../../reference/subsystems/layout.md
  - ../../reference/subsystems/layering.md
---

# ADR-0081: Layout frames are formed in eye space against a host-set surface

## Status

Accepted (2026-12-02)

## Context

The Layout component (ISO/IEC 19775-1 §36) places content in screen units: a
`Layout` sizes and aligns a rectangle in FRACTION or PIXEL units, `ScreenGroup` makes
one unit one pixel, and `ScreenFontStyle` sizes text in points. Those frames depend on
the layer's camera and on the pixel size of the region being drawn, which a headless
SDK does not know. §36 also leaves open how a layout in a perspective view is
measured, and the X3DUOM lists `align`, `offsetUnits`, `sizeUnits` and `scaleMode` as
tuples (`"LEFT" "BOTTOM"`), which the generator turned into tuple enums that no
authored value matched, so every authored value was dropped.

## Decision

1. **The host sets the surface.** `X3DExecutionContext::setSurface({width, height,
   pixelsPerPoint})` gives the pixel size of the drawing surface and the points-to-pixels
   ratio (default 800 x 600, 96/72). A region's pixel size is the surface times its
   composed viewport fractions.
2. **Frames are formed in eye space.** At a layout node the walker takes the node's
   eye-space origin and orientation and replaces its scale and offset. Metres per pixel
   are measured at the node's depth for a perspective camera (the shorter side of the
   region spans `fieldOfView`) and from the widened `fieldOfView` box for an
   orthographic one. X_ITE measures perspective layouts at the near plane; for an
   orthographic camera, which `LayoutLayer` uses, the two agree.
3. **One walker for drawing and picking.** `layout::FrameWalker` composes the frames
   along a root..node path. `SceneExtractor` and `PickSystem` both use it, and a
   pointing sensor under a layout takes its frame from the pick path, so drawn,
   picked and reported coordinates agree.
4. **A viewport region is a new outermost rectangle.** Under ADR-0035 a region is
   drawn with its own projection, so a layout inside a region (the layer's, a
   Viewport grouping node, or `LayoutGroup.viewport`) is measured against that region.
5. **A LayoutLayer without a Viewpoint has a default OrthoViewpoint** at `0 0 10`
   with `fieldOfView -1 -1 1 1`, as in X_ITE.
6. **Tuple vocabularies are token vocabularies.** A bounded MF SimpleType whose every
   value is a tuple of quoted tokens generates an enum of the distinct tokens, so
   `align='"LEFT" "TOP"'` reads as `[LEFT, TOP]`.

## Consequences

- Hosts that draw layouts must call `setSurface` when the window or pixel density
  changes. `delta()` re-publishes the frames of layout-dependent items on any camera or
  surface change.
- Layout frames are recomposed from the root at each layout node, which costs a path
  walk per layout node; layouts are few in practice.
- `LayoutAlignChoices`, `LayoutUnitsChoices` and `LayoutScaleModeChoices` change from
  tuple members (`LEFT_TOP`) to token members (`LEFT`, `TOP`).
- View-dependent systems (ProximitySensor, VisibilitySensor, TransformSensor, LOD) take
  their frame through `X3DExecutionContext::frameOf`, which forms the layout frames
  above a node; scenes without screen-relative nodes keep the cached first-path frame.

## Related

- [ADR-0035: Viewport.clipBoundary Uses glViewport (Remap) Semantics](0035-viewport-clipboundary-glviewport.md)
- [Layout](../../reference/subsystems/layout.md)
- [Layering](../../reference/subsystems/layering.md)
