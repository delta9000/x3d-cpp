---
title: Native host contract
summary: The rules a host follows for session ownership, input, mutation, deltas, lifetimes and resources.
tags: [reference, embedding, extraction]
updated: 2026-12-23
related:
  - ../how-to/integrate-a-native-host.md
  - ../explanation/tick-model.md
  - seam-matrix.md
---

# Native host contract

For an in-tree C++20 host, include `x3d/sdk.hpp` and link
`x3d_cpp::sdk`. External hosts use the [C ABI](c-api/index.md#host-feature-coverage)
([ADR-0122](../explanation/decisions/0122-api-roles.md)). `RuntimeSession` creates no window, graphics device or
renderer. The host owns presentation, input mapping, frame pacing and GPU
lifetime.

For the steps, see [Integrate a native host](../how-to/integrate-a-native-host.md).
For signatures and option defaults, see [RuntimeSession and SessionOptions](runtime-session.md).
For the reasoning, see [The tick model](../explanation/tick-model.md).

## Session

| Rule | Detail |
|---|---|
| Ownership | `RuntimeSession::create(document, options)` owns the document, context and extractor in dependency order |
| Movement | The session is heap-pinned and cannot move; its `unique_ptr` can |
| Standard behaviors | Attached by default |
| Pointer navigation | Enable `SessionOptions::interaction.navigation` |
| Sensors and Anchors with host navigation | Enable `SessionOptions::interaction.pointingSensors` and `.anchors`, then query `session->interactionTargets(hit)` before claiming a trigger. See [host-owned navigation](subsystems/system-pointing.md#host-owned-navigation) |
| Scripts, physics | Set [`SessionOptions::scripts` and `.physics`](runtime-session.md#sessionoptions) with an engine |
| Audio | Needs separate wiring; see [Sound](subsystems/sound.md) |
| Reload | No transactional reload API. Prepare a new session and swap it at a frame boundary |

## Tick order

One host thread at a time drives the session. A loader thread may create it
and hand it to the frame thread between frames:

1. Supply mapped input and tracking pose.
2. Call `tick(now)` with simulation time in seconds.
3. Consume and apply `delta()` before the next tick.
4. Submit renderer work with host-owned view, projection and synchronization.

- The dirty set covers one tick. Consume a delta after every simulation
  substep to keep deltas incremental. When a skipped tick changed the scene,
  the next `delta()` is a replacement delta (every old ID removed, every
  current ID added).
- Callbacks run synchronously. Avoid concurrent mutation, extraction and
  reentrant calls.

### Sharing callbacks between sessions

Sessions on different threads need no locking between them. A callback
(resolver, decoder, font metrics, C handler) runs on the thread inside the call
that needs it. One given to sessions on different threads must allow concurrent
calls. Of the backends in the SDK:

| Backend | Shared between threads |
|---|---|
| `makeHttpResolver`, `makeFtpResolver`, `makeFileResolver`, `makeStbTextureResolver`, `makeWuffsTextureResolver`, `makeKtx2TextureResolver` | Yes |
| `makeStbttFontMetrics`, `makeStbttFaceMetrics`, and the metrics of `makeStbttGlyphAtlas` and `makeStbttFaceAtlas` | Yes |
| `makeUdpDisNetwork` | Yes: each session opens channels of its own |
| `LoopbackNetwork` (DIS) | No: its channels share their queues without locking. Sessions that exchange PDUs over it run one at a time. |
| `StbttFontLibrary` | No: `update` replaces the fonts that `metrics()` reads. Make one per session. |
| `makePlMpegMovieDecoder` | No: copies share the decoding position of each url. Make one per session. |
| `io::plmpeg::Movie` | One thread at a time calls `frame`. The rest may run meanwhile, and each `sound()` track belongs to the thread that renders it. |
| `ScriptEngine` and physics backends | No: make one per session. |

## Input and view conventions

| Call | Convention |
|---|---|
| `setPointer` | Takes a world-space ray |
| `setPointerPresent` | Whether the cursor is inside the view. Pointing sensors, Anchors and pointer navigation ignore the pointer while it is absent (the default) |
| `setSurface({width, height, pixelsPerPoint})` | Framebuffer size in pixels and pixels per point for layout frames. Defaults to 800 x 600 and 96/72; set it before the first snapshot and on every resize |
| `setViews` | Register [display views](subsystems/system-viewdependent.md#multiple-views) before ticking. Consume each indexed feed before requesting the next. |
| `setHeadPose` | Composes tracking after the bound Viewpoint and navigation offset; with no bound Viewpoint it composes after the default viewer at (0 0 10) |
| `context().setViewerWorldPose(m)` | Rigid camera-to-world override. Works without a Viewpoint; stays active across binds and `setHeadPose` calls until cleared. Set it before ticking view-dependent systems |
| `context().clearViewerWorldPose()` | Returns camera control to the bound Viewpoint and the stored relative inputs |
| `context().boundViewpointWorldPose()` | The authored bound viewpoint only: excludes navigation, head tracking and the override; identity when no Viewpoint is bound |

From C, `x3d_session_set_viewer_pose` sets or clears the override.
`setViewerWorldPose` returns `false` and keeps the previous pose for a
non-finite matrix or one with scale, shear or reflection beyond a 1e-3
tolerance. Small float drift is re-orthonormalized. See
[ADR-0065](../explanation/decisions/0065-absolute-viewer-world-pose.md).

The host owns unprojection, device mapping, per-eye projection and graphics
API clip conventions.

## Mutation

| Way to change the scene | Behavior |
|---|---|
| `context.writeField` between ticks | Writes storage immediately. The next tick settles the change for extraction, bounds and picking |
| `context.writeField` from `System::update` | Writes storage and tracks the change in the active tick |
| `context.postEvent` | Queues an X3D input event for cascade delivery |
| `context.postOutputEvent` | Queues a System's generated outputOnly value for cascade delivery |
| Raw generated setter | Bypasses context dirty tracking |

- Check [`FieldWriteResult`](subsystems/execution-context.md#event-injection-and-direct-writes)
  after each direct write.
- Take a completed tick's delta before writing the next frame's edits.
  See the [delta contract](subsystems/extract.md#one-delta-per-tick-contract)
  for pulls while writes await propagation.
- Settlement can run a System more than once during one tick. A System that
  drains a host queue must consume it once.
- A field write does not enroll arbitrary behavior nodes, resolve new ROUTEs
  or repair every scene index.

### What an edit costs in extraction

| Edit | Extraction path |
|---|---|
| Eligible Inline loads or unloads in one tick, one URL change, or children added to, removed from or replaced in a Group or Transform | A scoped delta removes or adds only affected placements. Other IDs and meshes stay live |
| Any other structural SFNode/MFNode edit, `visible` change | Replacement delta |
| Scoped descriptor or visibility-hint change | Can require a replacement delta |
| Ordinary scalar geometry, material or TRS edit | Incremental channels where possible |
| Node-reference edit in the same tick as a selection change | Replacement delta |

Don't assume subtree-cost updates. Which Inline and child edits stay scoped,
and what a replacement resets, is in
[structural deltas](subsystems/extract-deltas.md#structural-deltas).

### Switch and LOD selection changes

These rules apply within one [view and baseline](subsystems/extract-deltas.md#placement-identity).

- Unaffected placements keep their `RenderItemId`s and mesh payloads; only
  placements entering or leaving the active selection appear in `removed` and
  `added`.
- An unedited level that leaves and re-enters comes back under the same
  `GeomId`, so a `GeomId`-keyed upload cache can keep its buffers across LOD
  boundary crossings.

The full rules, including which update channels a surviving placement gets,
are in [view-dependent placements](subsystems/extract-deltas.md#view-dependent-placements)
and [ADR-0069](../explanation/decisions/0069-selection-deltas-and-cheap-ticks.md).

### Light and environment flags

Lights, camera, Background and Fog have a flag; other scene-level values, such
as the headlight, [do not](subsystems/extract.md#renderdelta).

| Flag | Set when |
|---|---|
| `lightsChanged` | The complete world-resolved light list differs from the last published one, including scope, attenuation, radius and shadow controls. Covers lights the geometry walk does not reach (`visible=FALSE`, `Collision.proxy`). False on an idle tick or unrelated animation; true on a `fullSnapshot()` |
| `backgroundChanged` | `BackgroundDesc::revision` moved since the last delta; true on a `fullSnapshot()` |
| `cameraChanged` | The navigation layer's camera (view matrix, field of view, clip planes, projection) differs from the one the last delta saw; true on a `fullSnapshot()` |
| `fogChanged` | The bound Fog value (colour, type, world-scaled range) differs from the one the last delta saw, or `snapshotLocalFogs()` changed; true on a `fullSnapshot()` |

Selection and replacement deltas compare these flags against the previous
delta too.

`snapshotLights()` owns the indices that items reference. An advancing
`delta()` re-collects it and re-tags live items when the published list
changed or a light node was written. An arriving or leaving light can shift the
indices of every placement and lists none of them in the other channels, so
read `lightsOf()` again for each live ID when `lightsChanged` is set. `lightFrame()` packages the list and every
placement's set as one immutable, revisioned value; see
[light frames](subsystems/extract.md#light-frames).

## Delta consumption

- `RenderDelta` identifies placements. Read `extractor.item(id)` and copy the
  descriptor fields you need before the next mutation or extraction.
- Apply removals before additions; replacement can reuse dense IDs.
- Apply every update list and flag your renderer supports.
  [RenderDelta](subsystems/extract.md#renderdelta) says what to read again for
  each, with a compiled example.
- A `fullSnapshot()` replaces the host's placement set. It does not append.
- Track the live set from deltas. `itemCount()` can include old slots.
- Draw in `placementOrder()` (`x3d_session_item_order` in C), not in ID order.
  It decides coplanar surfaces and blended surfaces at one distance, and IDs
  stop following it once a delta adds a placement.

## Identity and lifetime

| Thing | Rule |
|---|---|
| `RenderItemId`, pointer-based `PathKey`, `GeomId` | Local identities. [Placement IDs](subsystems/extract-deltas.md#placement-identity) repeat for identical replays. Keep handles within their baseline |
| ID-indexed host state | Clear it on unload. Use a host-owned session or baseline epoch when buffering frames |
| `MeshRef`, `TexturePixelsRef` | Retain immutable CPU payloads |
| A copied descriptor | Its raw node, path, light and skin identities stay non-owning |
| Skin items | Corner remaps live on the shared mesh; the skin descriptor carries binding and pose state |
| GPU resource retirement | Defer with the host's own fences or timeline values |
| Distributed rendering | Needs a separate, versioned host protocol |

## Resources

| Topic | Rule |
|---|---|
| Parse-time loading | Defaults can read local files, even through `parseDocument`. For complete control, parse memory with explicit EXTERNPROTO and Inline callbacks |
| Denying access | Use callable deny resolvers. Empty callbacks are not a global resource policy |
| Parse-time resolution | Must complete synchronously or fail |
| Session options | Separate asset, texture, runtime Inline, base URL and shader configuration. One callback does not configure every resource path |
| `textureResolverWithBase`, `assetResolverWithBase` | Optional variants that receive the authored URL and the requesting node's source base; see [ADR-0063](../explanation/decisions/0063-resolver-base-urls.md) |
| `Pending` | Creates no background job. The host owns loading, timeout and cancellation. Advancing deltas retry pending texture and geometry resources |
| Ready textures | Memoized. Changing bytes behind an unchanged Ready URL requires a full snapshot |
| Failed textures | Not polled again automatically |

## Errors

- Parse warnings, rejected routes, skipped geometry and extraction budgets are
  reported, not thrown. Inspect them before accepting a scene.
- Unresolved DEF or IMPORT endpoints can be skipped silently, so an empty
  rejection list is not sufficient evidence. The example checks an expected
  `routesAdded` count.
- A budget-exceeded snapshot is partial. Reject it before publishing it as
  authoritative state, and require a successful full snapshot before resuming
  deltas.
- Exceptions do not imply rollback. Preserve the host's last valid state or
  recreate the session according to host policy.

## Evidence and limits

`examples/embed_minimal/native_host.cpp` exercises a CPU mirror of the render
feed with static meshes and Phong materials. It runs in-tree as
`x3d_native_host_contract`. These are library-boundary checks, not Vulkan or CAVEOS renderer validation.

The render feed is experimental; the [seam matrix](seam-matrix.md) records its
state. Pin an SDK revision during integration and test the actual host. The
example does not establish full X3D conformance, thread safety, hard
real-time bounds or hardware rendering correctness.
