---
title: Drive the context and extractor directly
summary: Use X3DExecutionContext and SceneExtractor without RuntimeSession when you need control over what is attached.
tags: [how-to, execution, extraction, embedding]
updated: 2026-12-16
related:
  - ../reference/subsystems/execution-context.md
  - ../reference/subsystems/extract.md
---

# Drive the context and extractor directly

Wire the context and extractor yourself when you want to choose which
behaviors run. Link `x3d_cpp::sdk`, include `x3d/sdk.hpp`, and declare
`namespace sdk = x3d::sdk;`. For the file example, use a scene saved as
`scene.x3dv` in your application's working directory.

## 1. Load

```cpp
sdk::X3DDocument doc = sdk::parseFile("scene.x3dv");
```

For XML already in memory, initialize `doc` with
`sdk::parseDocument(text, sdk::Encoding::XML)`. Keep `doc` alive until after
you destroy the extractor and context.

## 2. Build the context

```cpp
sdk::X3DExecutionContext ctx;
ctx.buildSceneGraph(doc.scene);                       // transforms, binding stacks, pick tree
const auto routes = ctx.buildFrom(doc.scene);
x3d::runtime::attachStandardRuntime(doc.scene, ctx);  // built-in behaviors
```

Check `routes.rejected` for ROUTEs the context could not wire. Call
`attachStandardRuntime` for built-in scene behavior such as TimeSensors and
interpolators, or register the systems you need explicitly.

For pointing sensors and Anchor activation with host-owned navigation, add
`x3d::runtime::attachInteraction(doc.scene, ctx, {.pointingSensors = true, .anchors = true})`.
See [Host-owned navigation](../reference/subsystems/system-pointing.md#host-owned-navigation)
for the callback and target query.

## 3. Tick

```cpp
ctx.tick(now);
```

Pass the current time in seconds, starting at zero for a scene-relative
timeline. If you need pointing-device sensors, call
`x3d::runtime::attachInteraction(doc.scene, ctx, {.pointingSensors = true})` after setting up the
context. Before each tick, pass a world-space `sdk::Ray` to
`ctx.setPointer(worldRay)` and the button state to `ctx.setPointerButton(down)`.

After the tick, read `ctx.worldTransform(node)`, `ctx.worldBounds(node)`,
`ctx.viewMatrix()`, `ctx.pick(ray)` and the bound-node accessors.

## 4. Extract

```cpp
sdk::SceneExtractor ex(ctx, doc.scene);
sdk::RenderDelta f0 = ex.fullSnapshot();
for (auto id : f0.added) {
  const sdk::RenderItem &ri = ex.item(id);   // ri.mesh, ri.material, ri.worldTransform
}
```

For each subsequent frame, tick the context with the new time and then read
the delta:

```cpp
ctx.tick(now);
sdk::RenderDelta d = ex.delta();
```

Per-frame descriptors come from `ex.camera()`, `ex.snapshotLights()` with
`ex.lightsOf(id)`, `ex.background()` and `ex.sceneWorldBounds()`.

## 5. Serialize, if you need to

```cpp
std::string xml = sdk::XmlWriter{}.writeDocument(doc);
```

Use `JsonWriter` or `VrmlWriter` to write another encoding.

## Complete programs

| File | Shows |
|---|---|
| `examples/01_load_validate_convert.cpp` | Load, report diagnostics, convert |
| `examples/02_extract_render_feed.cpp` | Context, snapshot, items, camera, lights, delta |
| `examples/03_attach_behavior_tick.cpp` | A custom System and ticks |

The contracts are in
[Execution context](../reference/subsystems/execution-context.md) and
[Extraction pipeline](../reference/subsystems/extract.md).
