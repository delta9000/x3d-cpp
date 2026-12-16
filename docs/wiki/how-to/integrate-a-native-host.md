---
title: Integrate a native host
summary: Wire a RuntimeSession into an application frame loop with input, a camera and scene acceptance checks.
tags: [how-to, embedding]
updated: 2026-12-16
related:
  - ../reference/native-host-contract.md
  - supply-resources.md
  - ../tutorials/first-scene.md
---

# Integrate a native host

This guide wires the runtime into an application that already has a window, a
renderer and an event loop. It assumes you have linked `x3d_cpp::sdk`
([Build, embed and install x3d-cpp](build-and-install.md)) and know the three calls
from [the first tutorial](../tutorials/first-scene.md). The rules behind each
step are in the [native host contract](../reference/native-host-contract.md).
Method signatures and option defaults are in
[RuntimeSession and SessionOptions](../reference/runtime-session.md).

## 1. Create the session

```cpp
sdk::SessionOptions options;
options.interaction.pointingSensors = true;
options.interaction.anchors = true;
options.interaction.navigation = true;
auto session = sdk::RuntimeSession::create(sdk::parseFile(path), options);
```

If your host owns navigation, leave `options.interaction.navigation` false.
Set `options.anchorActivationHandler` to queue work for external Anchor URLs
and process that work after the tick returns. See
[Anchor activation](../reference/runtime-session.md#anchor-activation).
For resource callbacks, see [Supply resources through the seams](supply-resources.md).

Catch `std::exception` around loading and session creation at your application's
scene-loading boundary. An unreadable file, corrupt gzip input, an unknown
encoding or a fatal parse error can throw. Report `error.what()` and keep the
previous scene, or abort the load, before inspecting a new session.

## 2. Check the scene before you accept it

After loading succeeds, recoverable problems remain in diagnostics. Before you
show the scene, check:

| Check | Where |
|---|---|
| Range, PROTO and Inline warnings | `session->document().rangeWarnings`, `.protoWarnings`, `.inlineWarnings` |
| Rejected ROUTEs | `session->routes().rejected` |
| Silently skipped ROUTE endpoints | Compare `session->routes().routesAdded` with the count you expect |
| Geometry the extractor does not emit | `session->extractor().skippedGeometryCounts()`; with an external geometry resolver also `failedGeometryCounts()` |
| A partial snapshot | `session->extractor().budgetExceeded()` after `fullSnapshot()`; reject the snapshot if true |

## 3. Upload the first snapshot

```cpp
sdk::RenderDelta first = session->fullSnapshot();
for (sdk::RenderItemId id : first.added) {
  const sdk::RenderItem &item = session->extractor().item(id);
  // Upload *item.mesh, item.material and item.worldTransform.
}
```

Copy what you need from `item` now. The reference is valid only until the next
mutation or extraction.

## 4. Run the frame loop

Do these in order, on one thread, every frame. Pointing sensors, Anchors and
pointer navigation see the pointer only while it is present, so report whether
the cursor is inside the view. Report each button press and release from the
window system's event as it arrives, after setting the ray of that moment: the
SDK queues them, so a click shorter than a frame still reaches the scene.
Layout and screen-space nodes size against the surface, which defaults to
800 x 600 pixels, so pass your framebuffer size before the first snapshot and
again on every resize.

```cpp
if (resized)                                  // 0. at start and on resize
  session->context().setSurface({widthPx, heightPx, pixelsPerPoint});
session->context().setPointer(worldRay);      // 1. input since the last tick
session->context().setPointerPresent(inView);
session->context().setPointerButton(down);
session->tick(now);                           // 2. advance; now is in seconds
sdk::RenderDelta d = session->delta();        // 3. take the delta once
for (auto id : d.removed) { /* destroy */ }   //    removals first
for (auto id : d.added)   { /* create */ }
// then d.updatedTransform, d.updatedGeometry, d.updatedMaterial,
// d.updatedSkinPose and the camera, light, background and fog flags
// 4. draw
```

If you run simulation substeps without presenting, take the delta after each
one. If you miss one that changed the scene, the next `delta()` removes every
old ID and adds the current set; apply it like any other delta.

## 5. Drive the camera

Choose one:

- **Let the scene drive.** Read `viewMatrix()` after the tick. Pass head
  tracking with `setHeadPose`; it composes after the bound Viewpoint and the
  navigation offset.
- **Own the camera.** Pass your rigid camera-to-world matrix before the tick:

    ```cpp
    session->context().setViewerWorldPose(worldFromHead);
    session->tick(now);
    ```

    Check the return value: a non-finite or non-rigid matrix is refused and the
    previous pose is kept. Call `clearViewerWorldPose()` to hand control back.

## 6. Change the scene from the host

Apply an edit on the session thread before the frame's `tick()`. For example,
use a Transform pointer from the session to move that node.

```cpp
const auto result = session->context().writeField(
    transform, "translation", x3d::core::SFVec3f{3, 0, 0});
```

Check for `sdk::FieldWriteResult::Ok` and use
`sdk::fieldWriteResultName(result)` when reporting a failure. Tick and consume
the delta as in step 4, then read the updated transform, bounds or pick result.

Use `context.postEvent` when the edit should arrive as an X3D input event.
For per-tick logic, see [Add a behavior System](add-a-behavior-system.md). To
replace the whole scene, build a new session and swap it at a frame boundary.

## 7. Retire GPU resources safely

Removed placements can still be in flight on the GPU. Defer destruction with
your own fences. Clear any state indexed by `RenderItemId` when you unload a
session, because the IDs are local to it.

## See it working

`examples/embed_minimal/native_host.cpp` is a renderer-free host that follows
these steps. To build and run it from the checkout, with x3d-cpp added to the
example's build:

```sh
cmake -S examples/embed_minimal -B build-host -G Ninja
cmake --build build-host --target x3d_embed_native_host
./build-host/x3d_embed_native_host
```

## Related

- [Measure tick phases](measure-tick-phases.md)
- [Seam matrix](../reference/seam-matrix.md)
