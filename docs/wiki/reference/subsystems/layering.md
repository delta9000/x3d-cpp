---
title: "Layering"
summary: "How the runtime and render feed handle §35 layers: ordinals and render order, per-layer bindings and cameras, viewport regions, lights, view-dependent nodes, and picking."
tags: [subsystem, layering, viewport, extract, render-feed, binding-stack, picking]
updated: 2026-12-02
related:
  - extract.md
  - system-viewpointbind.md
  - system-pointing.md
  - layout.md
  - ../examples/cpu-raster.md
  - ../examples/poc-renderer.md
  - ../../explanation/decisions/0035-viewport-clipboundary-glviewport.md
---

# Layering

## Purpose

The Layering component (ISO/IEC 19775-1 §35) splits a scene into layers that are
drawn one over another, each into its own region of the render surface. The SDK
does not composite anything itself: the extractor tells a renderer which layers
to draw, in which order, into which rectangle, from which camera, and which
items belong to each. The runtime keeps a separate set of bound nodes, a
separate camera and a separate pick pass for each layer.

## Behavior

| Rule | Source | What the SDK does |
|---|---|---|
| Layer ordinals | §35.4.2 | Ordinal 0 is the content outside the LayerSet; ordinal k is the k-th entry of `LayerSet.layers`. |
| Render order | §35.4.2 | `layers()` lists entries in `LayerSet.order`; the first is drawn at the bottom, later entries on top. |
| Unlisted layers | §35.4.2 | A layer absent from `order` produces no items. The default `order` `[0]` renders only the content outside the LayerSet. |
| Repeated ordinals | §35.4.2 | A repeated ordinal is a second `layers()` entry; its items are emitted once and drawn again. |
| Invalid ordinals | §35.4.2 | Negative and out-of-range ordinals are ignored. |
| Invisible layer | §35.3.1 `visible` | A layer with `visible` FALSE produces no items and no `layers()` entry. |
| Active layer | §35.4.2 `activeLayer` | `LayerDesc.active` marks the navigation layer. Navigation, head tracking and `setViewerWorldPose` move only its camera. An ordinal that names no layer falls back to layer 0. |
| Binding stacks | §35.2.3 | Each layer has its own Viewpoint, NavigationInfo, Background and Fog stacks, and default-binds the first of each (see [Viewpoint binding](system-viewpointbind.md#layers)). |
| Camera | §35.2.3 | `LayerDesc.camera` is built from the layer's own bound Viewpoint. A layer with none gets the default camera; a LayoutLayer with none gets the default OrthoViewpoint (see [Layout](layout.md)). |
| Background, Fog | §35.2.3 | `LayerDesc.background` and `LayerDesc.fog` come from the layer's own stacks. `LayerDesc.headlight` and `LayerDesc.navigationInfo` from its NavigationInfo. |
| Lights | §35.2.3 | A light illuminates only items in its own layer, whatever its `global` value. |
| View-dependent nodes | §35.2.3 | Billboard, LOD, GeoLOD, ProximitySensor, VisibilitySensor and the Sound listener use the camera of the node's own layer. |
| Pickable | §35.3.1 `pickable` | `LayerDesc.pickable` carries the live value; `PickSystem` skips non-pickable layers and layers that are not drawn. |
| Picking | §35.2.3 | Each layer is picked with its own ray. The topmost hit wins; a miss falls through to the layer below (see [Pointing](system-pointing.md#layers)). |
| Viewport region | §35.4.3, [ADR-0035](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md) | `Layer.viewport` and `LayoutLayer.viewport` set the layer's region. A Viewport grouping node and `LayoutGroup.viewport` nest a region inside the enclosing one. |
| Region edits | §35.4.3 | A `clipBoundary` edit on any viewport an item depends on replaces the `delta()` baseline, so every item carries its new region. |

`Viewport`'s default containerField is `viewport`. To use a Viewport as a grouping
node inside a layer, author it with `containerField='children'`.

## Renderer contract

Call `X3DExecutionContext::setSurface({width, height, pixelsPerPoint})` before
extracting the frame and whenever the framebuffer size or pixel density changes.
This sets the surface used for [Layout frames](layout.md). Draw with the
resulting `RenderItem.worldTransform`.

Composite each `LayerDesc` in `SceneExtractor::layers()` in the order returned.

1. Map `LayerDesc.viewport` to pixels with `viewportRegion(fractions, W, H)`.
   Skip an empty region. Set the viewport and scissor to that rectangle,
   and build the perspective or orthographic projection from
   `LayerDesc.camera` and `ViewportRegion.aspect`.
2. Clear depth inside the layer's region. Paint a bound
   `LayerDesc.background` into the region, even when the layer has no items.
   A layer without a bound Background keeps the accumulated color.
3. Draw the live items whose `RenderItem.layer` equals `LayerDesc.ordinal`. An
   item with a nested region uses the viewport, scissor, and projection
   aspect of its composed `RenderItem.viewport`. Skip items whose region is
   empty. Use `LayerDesc.fog`, `LayerDesc.headlight`, and the layer's lights
   for shading.

For pointer input, build one ray per drawn, pickable layer with
`cameraRay(LayerDesc.camera, region, px, py)` and pass the list, in
`layers()` order, to `X3DExecutionContext::setPointerLayerRays`.
`LayerDesc.active` selects the layer for navigation input.
`SceneExtractor::camera()`, `background()` and `fog()` with no argument answer
for the active layer.

`ViewportFractions` components are clamped to [0,1]. A reversed pair (left > right
or bottom > top) is a zero-area region that draws nothing.

For scenes with a `LayerSet`, both examples use positive
`Viewpoint.nearDistance` and `Viewpoint.farDistance` when authored.
`NavigationInfo.avatarSize[0]` and `visibilityLimit` supply fallback clip
distances. The near distance fallback is half the avatar radius.

## Key files

| File | Role |
|---|---|
| `runtime/scene/Layering.hpp` | `LayerIndex` (node to layer), `rendered()`, `pickable()`, `activeLayer()`, `layerOfPath()` |
| `runtime/extract/RenderItem.hpp` | `ViewportFractions`, `ViewportRegion`, `viewportRegion()`, `LayerDesc`, `cameraRay()` |
| `runtime/extract/SceneExtractor.hpp` | `layers()`, `camera(layer)`, `background(layer)`, `fog(layer)`, `RenderItem.layer` and `RenderItem.viewport`, per-layer lights and view-dependent selection |
| `runtime/scene/BindingSystem.hpp` | Binding stacks keyed by (layer, category) |
| `runtime/events/X3DExecutionContext.hpp` | `layerOf()`, `activeLayer()`, `bound*(layer)`, `viewMatrix(layer)`, `pick(ray, layer)`, `pickPointer()` |
| `runtime/scene/PickSystem.hpp` | Drawn and `pickable` filtering, `PickResult.layer` |

## Interfaces and seams

```cpp
// runtime/extract/RenderItem.hpp
struct ViewportFractions { float left, right, bottom, top; /* full(), empty(), nested() */ };
struct ViewportRegion { int x, y, width, height; float aspect; };
ViewportRegion viewportRegion(const ViewportFractions &, int surfaceWidth, int surfaceHeight);
struct LayerDesc { const X3DNode *node; int ordinal; ViewportFractions viewport;
                   bool pickable; bool active; CameraDesc camera;
                   BackgroundDesc background; FogDesc fog;
                   const X3DNode *navigationInfo; bool headlight; };
Ray cameraRay(const CameraDesc &, const ViewportRegion &, float px, float py);

// runtime/extract/SceneExtractor.hpp
std::vector<LayerDesc> SceneExtractor::layers() const;  // render order
// RenderItem::layer (ordinal), RenderItem::viewport (composed surface fractions)
CameraDesc SceneExtractor::camera(const X3DNode *layer) const;  // also background(), fog()

// runtime/events/X3DExecutionContext.hpp
const X3DNode *layerOf(const X3DNode *) const;   // nullptr = layer 0
const X3DNode *activeLayer() const;
X3DNode *boundViewpoint(const X3DNode *layer) const;  // and NavigationInfo, Background, Fog
Mat4 viewMatrix(const X3DNode *layer) const;
PickResult pick(const Ray &, const X3DNode *layer) const;
void setPointerLayerRays(std::vector<PointerState::LayerRay>);
PickResult pickPointer() const;
```

## How it is tested

- `x3d_extract_tests`, `scene_extractor_layers_test.cpp`: ordinals, default
  order, repeated and invalid ordinals, invisible and non-pickable layers,
  nested viewport composition, `clipBoundary` edits through `delta()`,
  `LayoutGroup.viewport`, and `viewportRegion()` arithmetic.
- `x3d_extract_tests`, `layer_bindings_test.cpp`: per-layer bindings, cameras,
  Background and Fog, navigation and `activeLayer` switches, lights, Billboard,
  LOD and ProximitySensor viewers, picking with per-layer rays, and
  `cameraRay()`. It loads `tests/fixtures/layering/hud-layers.x3d`, the
  x3d-public HUD test scene.
- `x3d_extract_tests`, `scene_extractor_delta_contract_test.cpp`: `LayerSet.order`
  edits change delta membership.
- `x3d_geometry_scene_tests`, `pick_system_test.cpp`: `Layer.pickable`.
- `x3d_cpuraster_layer_compositing_test`: golden frame, order, viewport,
  depth reset, layer bindings, and pixel layout frames.
- `x3d_poc_layer_compositing_gl`: software GL framebuffer probes for layer
  compositing and bindings.

## Related specs and ADRs

- [ADR-0035: Viewport.clipBoundary uses glViewport (remap) semantics](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md)
- [Viewpoint binding](system-viewpointbind.md)
- [Pointing](system-pointing.md)
- [Extraction pipeline](extract.md)
- [Headless CPU rasterizer](../examples/cpu-raster.md)
- [PoC OpenGL renderer](../examples/poc-renderer.md)
