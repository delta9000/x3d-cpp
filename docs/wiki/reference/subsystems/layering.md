---
title: "Layering"
summary: "How the runtime and render feed handle §35 layers: ordinals and render order, per-layer bindings and cameras, viewport regions, lights, view-dependent nodes, and picking."
tags: [subsystem, layering, viewport, extract, render-feed, binding-stack, picking]
updated: 2026-12-12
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

The extractor supplies the ordered layers, cameras, bindings, and viewport
rectangles for a frame. The renderer composites the layers in that order.

## Behavior

| Rule | Source | What the SDK does |
|---|---|---|
| Layer ordinals | §35.4.2 | Ordinal 0 is the content outside the LayerSet; ordinal k is the k-th entry of `LayerSet.layers`. The SDK uses the 2013 numbering for compatibility with existing scenes. The 2023 edition assigns ordinal 0 to the first explicit layer. Finding `LAY-ORDINAL-BASE` records the decision. |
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
| Pickable | §35.3.1 `pickable` | `LayerDesc.pickable` carries the live value; `PickSystem` skips non-pickable layers and layers not listed in `order`. A layer with `visible` FALSE is still picked (§35.4.2). |
| Picking | §35.2.3 | Each layer is picked with its own ray. The topmost hit wins; a miss falls through to the layer below (see [Pointing](system-pointing.md#layers)). |
| Viewport region | §35.4.3, [ADR-0035](../../explanation/decisions/0035-viewport-clipboundary-glviewport.md) | `Layer.viewport` and `LayoutLayer.viewport` set the layer's region. A Viewport grouping node and `LayoutGroup.viewport` nest a region inside the enclosing one. |
| Region edits | §35.4.3 | A `clipBoundary` edit on any viewport an item depends on replaces the `delta()` baseline, so every item carries its new region. |

`Viewport`'s default containerField is `viewport`. To use a Viewport as a grouping
node inside a layer, author it with `containerField='children'`.

## Renderer contract

The CPU rasterizer and OpenGL PoC consume the same layer descriptors.

| Input | Renderer behavior |
|---|---|
| Surface size | Both hosts call `setSurface` before extraction. Layout frames use the pixel dimensions of their composed viewport. The PoC updates the surface on resize and uses the window content scale for point units. |
| `LayerDesc.viewport` | `viewportRegion(fractions, W, H)` floors the edges in framebuffer pixels. Empty regions produce no output. Each pass sets its viewport and scissor, then clears depth inside that rectangle. |
| `LayerDesc.background` | A bound Background paints the viewport even in a geometry-free layer. An absent Background preserves the accumulated color. |
| `RenderItem.layer`, `RenderItem.viewport`, `RenderItem.clip` | Draw the live placements of the layer in that slot. Slots sharing a Layer through USE draw the same placements. Each item uses its composed `viewport` region for remapping and projection aspect, and intersects it with `clipRegion(clip, W, H)` (`LayoutLayer` rectangle clipping, §36.4.3) for scissoring. |
| `LayerDesc.camera` | Perspective uses the shorter viewport dimension for the authored field of view. Orthographic projection centers the authored rectangle and widens it to fit the viewport aspect. |
| Clip planes with a `LayerSet` | Positive `nearDistance` and `farDistance` take precedence. A bound NavigationInfo supplies half the avatar radius and a positive `visibilityLimit` as fallbacks. An unspecified far limit accommodates the layer geometry. |
| Lighting | The examples use the layer's lights, headlight, and fog. Authored lights illuminate the whole layer in these examples. |
| Pointer | The PoC passes one ray per layer viewport. The pick finds the ray of a nested drawing region from it ([Pointing](system-pointing.md#what-a-pick-leaves-out)). The topmost pickable layer with a hit between its clip planes wins. A grabbed drag retains its layer's bearing when the pointer leaves that viewport. |

## Key files

| File | Role |
|---|---|
| `runtime/scene/Layering.hpp` | `LayerIndex` (node to layer), `listed()`, `rendered()`, `pickable()`, `activeLayer()`, `layerOfPath()` |
| `runtime/geometry/RenderItem.hpp` | `LayerDesc`, `BackgroundDesc` and `FogDesc` |
| `runtime/geometry/RenderItemView.hpp` | `CameraDesc`, `ViewportFractions`, `ViewportRegion` and declarations for viewport mapping and camera rays |
| `runtime/geometry/RenderItem.cpp` | Implements `viewportRegion()`, `clipRegion()`, `intersect()` and `cameraRay()` |
| `runtime/extract/SceneExtractor.hpp`, `runtime/extract/SceneExtractorQueries.cpp` | Declarations and implementations of `layers()`, `camera(layer)`, `background(layer)` and `fog(layer)` |
| `runtime/extract/SceneExtractor.cpp` | Resolves lights and view-dependent selections for each layer |
| `runtime/extract/RenderPlacement.hpp` | `RenderItem::layer`, `RenderItem::viewport` and `RenderItem::clip` |
| `runtime/scene/BindingSystem.hpp` | Binding stacks keyed by (layer, category) |
| `runtime/events/X3DExecutionContext.hpp` | `layerOf()`, `activeLayer()`, `bound*(layer)`, `viewMatrix(layer)`, `pick(ray, layer)`, `pickPointer()` |
| `runtime/scene/PickSystem.cpp` | Listed and `pickable` filtering, `PickResult.layer` |

## Interfaces and seams

```cpp
// runtime/geometry/RenderItemView.hpp
struct ViewportFractions { float left, right, bottom, top; /* full(), empty(), nested() */ };
struct ViewportRegion { int x, y, width, height; float aspect; };
ViewportRegion viewportRegion(const ViewportFractions &, int surfaceWidth, int surfaceHeight);
ViewportRegion clipRegion(const ViewportFractions &, int surfaceWidth, int surfaceHeight);
ViewportRegion intersect(const ViewportRegion &, const ViewportRegion &);
Ray cameraRay(const CameraDesc &, const ViewportRegion &, float px, float py, float *hostRange = nullptr);

// runtime/geometry/RenderItem.hpp
struct LayerDesc { const X3DNode *node; int ordinal; ViewportFractions viewport;
                   bool pickable; bool active; CameraDesc camera;
                   BackgroundDesc background; FogDesc fog;
                   const X3DNode *navigationInfo; bool headlight; };

// runtime/extract/SceneExtractor.hpp
std::vector<LayerDesc> SceneExtractor::layers() const;  // render order
CameraDesc SceneExtractor::camera(const X3DNode *layer) const;  // also background(), fog()

// runtime/events/X3DExecutionContext.hpp
const X3DNode *layerOf(const X3DNode *) const;   // nullptr = layer 0
const X3DNode *activeLayer() const;
X3DNode *boundViewpoint(const X3DNode *layer) const;  // and NavigationInfo, Background, Fog
Mat4 viewMatrix(const X3DNode *layer) const;
PickResult pick(const Ray &, const X3DNode *layer) const;
void setPointerLayerRays(std::vector<PointerState::LayerRay>, bool untilNextPointer = false);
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
- `x3d_geometry_scene`, `pick_system_test.cpp`: `Layer.pickable`.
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
