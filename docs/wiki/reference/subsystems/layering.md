---
title: "Layering"
summary: "How the render feed exposes §35 layers: the layer render list, per-item layer ordinals, and viewport regions."
tags: [subsystem, layering, viewport, extract, render-feed]
updated: 2026-12-02
related:
  - extract.md
  - system-viewpointbind.md
  - ../../explanation/decisions/0035-viewport-clipboundary-glviewport.md
---

# Layering

## Purpose

The Layering component (ISO/IEC 19775-1 §35) splits a scene into layers that are
drawn one over another, each into its own region of the render surface. The SDK
does not composite anything itself: the extractor tells a renderer which layers
to draw, in which order, into which rectangle, and which items belong to each.

## Behavior

| Rule | Source | What the SDK does |
|---|---|---|
| Layer ordinals | §35.4.2 | Ordinal 0 is the content outside the LayerSet; ordinal k is the k-th entry of `LayerSet.layers`. |
| Render order | §35.4.2 | `layers()` lists entries in `LayerSet.order`; the first is drawn at the bottom, later entries on top. |
| Unlisted layers | §35.4.2 | A layer absent from `order` produces no items. The default `order` `[0]` renders only the content outside the LayerSet. |
| Repeated ordinals | §35.4.2 | A repeated ordinal is a second `layers()` entry; its items are emitted once and drawn again. |
| Invalid ordinals | §35.4.2 | Negative and out-of-range ordinals are ignored. |
| Invisible layer | §35.3.1 `visible` | A layer with `visible` FALSE produces no items and no `layers()` entry. |
| Active layer | §35.4.2 `activeLayer` | `LayerDesc.active` marks the navigation layer. |
| Pickable | §35.3.1 `pickable` | `LayerDesc.pickable` carries the live value; `PickSystem` skips non-pickable layers. |
| Viewport region | §35.4.3, [ADR-0035](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md) | `Layer.viewport` sets the layer's region. A Viewport grouping node and `LayoutGroup.viewport` nest a region inside the enclosing one. |
| Region edits | §35.4.3 | A `clipBoundary` edit on any viewport an item depends on replaces the `delta()` baseline, so every item carries its new region. |

`Viewport`'s default containerField is `viewport`. To use a Viewport as a grouping
node inside a layer, author it with `containerField='children'`.

## Renderer contract

For each `LayerDesc` in `SceneExtractor::layers()`, in order:

1. Map `LayerDesc.viewport` to pixels with `viewportRegion(fractions, W, H)`.
   Set the device viewport and the scissor rectangle to the result, and build
   the projection with `ViewportRegion.aspect`.
2. Clear depth, so the layer is drawn over everything below it.
3. Draw the live items whose `RenderItem.layer` equals `LayerDesc.ordinal`. An
   item whose `RenderItem.viewport` differs from the layer's (a nested Viewport or
   LayoutGroup) is drawn with its own `viewportRegion()` as viewport and scissor.
   Skip items whose region is empty.

`ViewportFractions` components are clamped to [0,1]. A reversed pair (left > right
or bottom > top) is a zero-area region that draws nothing.

## Key files

| File | Role |
|---|---|
| `runtime/extract/RenderItem.hpp` | `ViewportFractions`, `ViewportRegion`, `viewportRegion()`, `LayerDesc` |
| `runtime/extract/SceneExtractor.hpp` | `layers()`, `RenderItem.layer` and `RenderItem.viewport`, LayerSet traversal |
| `runtime/scene/PickSystem.hpp` | `Layer.pickable` filtering |

## Interfaces and seams

```cpp
// runtime/extract/RenderItem.hpp
struct ViewportFractions { float left, right, bottom, top; /* full(), empty(), nested() */ };
struct ViewportRegion { int x, y, width, height; float aspect; };
ViewportRegion viewportRegion(const ViewportFractions &, int surfaceWidth, int surfaceHeight);
struct LayerDesc { const X3DNode *node; int ordinal; ViewportFractions viewport;
                   bool pickable; bool active; };

// runtime/extract/SceneExtractor.hpp
std::vector<LayerDesc> SceneExtractor::layers() const;  // render order
// RenderItem::layer (ordinal), RenderItem::viewport (composed surface fractions)
```

## How it is tested

- `x3d_extract_tests`, `scene_extractor_layers_test.cpp`: ordinals, default
  order, repeated and invalid ordinals, invisible and non-pickable layers,
  nested viewport composition, `clipBoundary` edits through `delta()`,
  `LayoutGroup.viewport`, and `viewportRegion()` arithmetic.
- `x3d_extract_tests`, `scene_extractor_delta_contract_test.cpp`: `LayerSet.order`
  edits change delta membership.
- `x3d_geometry_scene_tests`, `pick_system_test.cpp`: `Layer.pickable`.

## Related specs and ADRs

- [ADR-0035: Viewport.clipBoundary uses glViewport (remap) semantics](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md)
- [Viewpoint binding](system-viewpointbind.md)
- [Extraction pipeline](extract.md)
