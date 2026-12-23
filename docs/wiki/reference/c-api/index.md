---
title: C API
summary: "Build and link the C ABI, find which page covers each host feature, and look up field layouts, ownership, threading, status codes and ABI versions."
tags: [reference, c-api, sdk]
updated: 2026-12-23
related:
  - documents.md
  - sessions.md
  - views.md
  - render-feed.md
  - tiles.md
  - services.md
  - ../../how-to/use-x3d-cpp-from-c.md
  - ../../explanation/decisions/0089-c-api-abi.md
  - ../../explanation/decisions/0122-api-roles.md
  - ../../explanation/decisions/0131-c-abi-7.md
---

# C API

Include `<x3d/x3d_c.h>` from C99 or C++. Set
`X3D_CPP_BUILD_C_API=ON` to build the adapter; the `dev`, `ci` and `install`
presets enable it.

| Artefact | Where | Contents |
|---|---|---|
| `x3d_cpp::c_api` | Installed (`find_package(x3d_cpp)`) and build tree | Shared library that exports only the C entry points. Installed, it has the runtime linked in and needs no other x3d library ([ADR-0127](../../explanation/decisions/0127-install-ships-the-c-abi.md)). In a build tree with `X3D_CPP_SHARED_NODES=ON` it loads the runtime libraries beside it |
| `x3d_cpp::c_api_static` | Build tree only (`add_subdirectory`) | Static archive; the consumer links it with a C++ linker |

`cmake --install` needs `X3D_CPP_SHARED_NODES=OFF`, as in the `install`
preset, which also turns on X3DRC, external Script hosts and the extensions
([what an install holds](../../how-to/build-and-install.md#install-the-c-library-and-the-tools)).
To start, follow [Run your first scene from C](../../tutorials/first-scene-c.md);
[Use x3d-cpp from C](../../how-to/use-x3d-cpp-from-c.md) covers interaction and editing.

| Page | Covers |
|---|---|
| [Documents](documents.md) | Loading, validation, import, editing, load limits and cancel, the resource handler |
| [Sessions](sessions.md) | Session creation and ticks, fields and listeners, introspection, interaction, picking |
| [Views and visibility](views.md) | Host view volumes, per-view extraction and picking, placement visibility masks, projection and camera-fit helpers |
| [Render feed](render-feed.md) | Snapshots and deltas, meshes, materials, textures, lights, layers and the other per-frame data, shader programs, Text glyphs, external geometry |
| [3D Tiles](tiles.md) | The tileset controller, selections and tile metadata |
| [Physics, H-Anim, audio and Scripts](services.md) | Rigid-body state, H-Anim tables, mass and IK, audio pulls, Script engines and hosts |

## Host feature coverage

The C ABI is the boundary for hosts outside the source tree
([ADR-0122](../../explanation/decisions/0122-api-roles.md)): a host-facing C++
feature reaches C through the entries below, or is listed under
[C++ SDK features without a C entry point](#c-sdk-features-without-a-c-entry-point).
The focused C++ headers (`x3d/document.hpp`, `x3d/session.hpp`,
`x3d/extract.hpp`, `x3d/import.hpp`) split the `sdk.hpp` declarations by area.

| Feature | C++ entry | C entry | Page |
|---|---|---|---|
| Document load, validation and writers | `x3d/document.hpp`: `loadDocument`, `validate`, writers | `x3d_doc_load_memory`, `x3d_doc_validate`, `x3d_doc_write` | [Documents](documents.md) |
| Model import | `x3d/import.hpp`: `importFile`, `importGltf`, `importSplats` | `x3d_doc_import_file`, `x3d_doc_import_gltf`, `x3d_doc_import_splats` | [Documents](documents.md) |
| Document metadata | `X3DDocument::head` | `x3d_doc_meta_count`, `x3d_doc_meta_at` | [Documents](documents.md) |
| Profile and version fit | `fittingProfile`, `profileShortfalls`, `requiredVersion` | `x3d_doc_fitting_profile`, `x3d_doc_profile_shortfalls`, `x3d_doc_required_version` | [Documents](documents.md) |
| Sessions and ticks | `x3d/session.hpp`: `RuntimeSession::create`, `tick` | `x3d_session_create`, `x3d_session_tick` | [Sessions](sessions.md) |
| Loopback X3DRC | `x3drc::Server`, `WebSocketListener` | `x3d_session_x3drc_listen`, `x3d_session_x3drc_disconnect` | [Sessions](sessions.md#x3drc) |
| Tick phase timings | `RuntimeSession::tick` with `TickTimings` | `x3d_session_tick_timed` | [Sessions](sessions.md) |
| Node paths | `RuntimeSession::pathOf`, `findByPath`, `formatNodePath`, `parseNodePath` | `x3d_session_node_path`, `x3d_session_find_path` | [Sessions](sessions.md) |
| Live scene edits | `RuntimeSession::childNodes`, `createNodes`, `insertNode`, `removeNode`, `addRoute`, `removeRoute` | `x3d_session_child_at`, `x3d_session_create_nodes`, `x3d_session_insert`, `x3d_session_remove`, `x3d_session_add_route`, `x3d_session_remove_route` | [Sessions](sessions.md#editing-a-running-scene) |
| Inline and Anchor load reports | `RuntimeSession::newInlineWarnings`, `anchorDiagnostics` | `x3d_session_inline_diagnostics`, `x3d_session_anchor_diagnostics` | [Sessions](sessions.md) |
| ROUTE binding report | `RuntimeSession::routes` | `x3d_session_route_report` | [Sessions](sessions.md) |
| Tracked viewer pose | `X3DExecutionContext::setViewerWorldPose`, `clearViewerWorldPose` | `x3d_session_set_viewer_pose` | [Sessions](sessions.md#interaction) |
| Room and device input | `ext::installCaveInput`, `CaveInputSystem::submit`, `warnings` | `x3d_load_options.extensions`, `x3d_session_submit_room_frame`, `x3d_session_room_diagnostics` | [Sessions](sessions.md#room-and-device-input) |
| Viewpoint order | `X3DExecutionContext::sceneViewpoints` | `x3d_session_viewpoint_count`, `x3d_session_viewpoint_at`, `x3d_session_bind_viewpoint` | [Sessions](sessions.md#interaction) |
| Limits of documents loaded at run time | `SessionOptions::parseLimits` | `x3d_load_options` of the session's document | [Documents](documents.md#load-options-and-cancel) |
| Physics clock and capacity, Script and extraction limits, tessellation, voice count | `PhysicsOptions`, `JoltOptions`, `ScriptEngine`, `MeshBuildOptions`, `SoundSystem::setMaxVoices` | `x3d_session_options` | [Sessions](sessions.md#session-options) |
| Pointer rays per layer | `X3DExecutionContext::setPointerLayerRays` | `x3d_session_set_layer_rays` | [Sessions](sessions.md#interaction) |
| Pan and fit across host views | `NavigationSystem::pan`, `viewAll`, LOOKAT | `x3d_session_nav_pan`, `x3d_session_nav_view_all`, `x3d_session_set_nav_mode` | [Sessions](sessions.md#interaction) |
| Host view volumes and eyes | `RuntimeSession::setViews`, `ViewVolume`, `ViewEye`, `ClipDepth` | `x3d_session_set_views`, `x3d_view` | [Views](views.md#multiple-views) |
| Per-view LOD, Billboard and picking | `RuntimeSession::fullSnapshot`, `delta`, `pickAll` with a view index | The `view` argument of `x3d_session_snapshot`, `x3d_session_delta` and `x3d_session_pick` | [Views](views.md#multiple-views) |
| Pixel picking through host views | `RuntimeSession::pickPixel`, `cameraRay` | `x3d_session_pick` with `X3D_PICK_PIXEL` | [Views](views.md#multiple-views) |
| Drawing order | `SceneExtractor::placementOrder` | `x3d_session_item_order` | [Render feed](render-feed.md) |
| Placement visibility | `SceneExtractor::visiblePlacements` | `x3d_session_visible_items` | [Views](views.md#placement-visibility) |
| Reverse-Z and off-axis projections | `reverseProjection`, `offAxisProjection`, `reverseOffAxisProjection`, `offAxisView` | `x3d_reverse_projection`, `x3d_off_axis_projection` | [Views](views.md#placement-visibility) |
| Placement bounds without a mesh copy | `SceneExtractor::localBounds` | `x3d_item_info.bounds` | [Render feed](render-feed.md#placement-facts) |
| Final URL of a redirected resource | `AssetResult::finalUrl` | `x3d_resource_reply_url` | [Documents](documents.md#resource-handler) |
| Camera fit | `sceneWorldBounds`, `fitCamera`, `fitClipPlanes` | `x3d_session_bounds`, `x3d_fit_camera`, `x3d_fit_clip_planes` | [Views](views.md#placement-visibility) |
| Visible scene bounds | `X3DExecutionContext::visibleSceneBounds` | `x3d_session_visible_bounds` | [Views](views.md#placement-visibility) |
| Extraction | `x3d/extract.hpp`: `SceneExtractor::delta` | `x3d_session_delta`, `x3d_delta_view` and the item queries | [Render feed](render-feed.md) |
| [Placement identity](../subsystems/extract-deltas.md#placement-identity) | `RenderItemId` | `x3d_delta_view` IDs, `x3d_pick_hit.item_id` | [Render feed](render-feed.md) |
| Reverse-Z camera limits | `CameraDesc::nearPlane`, `farPlane`, `farLimited` | `x3d_camera_data.near_plane`, `far_plane`, `far_limited` | [Render feed](render-feed.md) |
| Material texture channels | `clampTextureChannels` | `x3d_session_item_material` | [Render feed](render-feed.md) |
| Environment light texture stages | `EnvironmentLightDesc::diffuseTexture`, `specularTexture` | `x3d_environment_lights_texture_stage_at` | [Render feed](render-feed.md) |
| Changed projectors and EnvironmentLights | `SceneExtractor::projectedLightRevisions` | `x3d_session_projected_light_revisions` | [Render feed](render-feed.md) |
| Shader uniform types | `uniformFieldType` | `x3d_shader_field_at` | [Render feed](render-feed.md#shader-programs) |
| Splat attributes | `drawSplats` input in the CPU renderer | `x3d_session_item_splats`, `x3d_splats_view`; [linear blending](../../explanation/decisions/0120-linear-splat-blending.md) is renderer policy | [Render feed](render-feed.md) |
| Splat level of detail | `SplatHierarchy`, `selectSplats`, `splatLodRows` | `x3d_splats_cut`, `x3d_splats_parents`, `x3d_splats_lod_rows` | [Render feed](render-feed.md) |
| Host document adaptation | Asset document resolvers, `ext::install`, `MeshBuildOptions::externalGeometryResolver` | `x3d_doc_load_memory`, `resource_handler`, `extensions`, `external_geometry` | [Host document adaptation](render-feed.md#host-document-adaptation) |
| External geometry | `ext::install`, `MeshBuildOptions::externalGeometryResolver`, `PackedMesh` | `x3d_load_options.extensions`, `x3d_session_options.external_geometry`, `x3d_session_item_mesh` | [Render feed](render-feed.md#external-geometry) |
| glTF export | `writeGlb` | `x3d_session_write_glb` | [Render feed](render-feed.md) |
| 3D Tiles projections and documents | `x3d::tiles::Tileset::tick`, `View::worldToClip`, `depth`, `tiles::documentOf` | `x3d_tileset_tick`, `x3d_tile_view.world_to_clip`, `clip_depth`, `x3d_tile_selection_document` | [3D Tiles](tiles.md) |
| Rigid-body state | `PhysicsSystem::bodyState` | `x3d_session_body_state` | [Services](services.md#rigid-body-physics) |
| H-Anim name tables, mass and IK | `standardJointNames`, `humanoidMassProperties`, `solveJointChainIK` | `x3d_hanim_name_at`, `x3d_session_hanim_mass`, `x3d_session_hanim_ik` | [Services](services.md#h-anim) |

## C++ SDK features without a C entry point

The C ABI reaches every host-facing feature except the ones below, which take
or return C++ types and stay in the C++ SDK
([ADR-0122](../../explanation/decisions/0122-api-roles.md)):

| C++ SDK feature | What a C host has |
|---|---|
| Host-implemented `ScriptEngine`, `PhysicsBackend`, `AudioBackend`, `TextureResolver`, `FontShaper` and `GeoProjection` | The backends linked into the library (`x3d_build_info.script_engine` and `physics_backend`, `enable_audio`), an out-of-process Script host (`x3d_script_host`), and the resource, texture decoder, glyph and shader callbacks in `x3d_session_options` |
| Host-registered `System` objects and extension nodes (`x3d/ext.hpp`) | No native class registration. For foreign geometry, see [host document adaptation](render-feed.md#host-document-adaptation). |
| `loadFile` with a `confineRoot` above the file's directory | `x3d_doc_load_file` reads includes only under the file's own directory. To read `../` urls, load from memory with a `resource_handler` |
| `WriterOptions::significantDigits`, `Vrml97Writer`, `CanonicalXmlWriter` | `x3d_doc_write` emits XML, ClassicVRML and JSON with shortest round-trip numbers. The installed `x3d convert` covers the rest |
| `ValidateOptions` (`fileHeader`, `resourceResolver`, `assetFiles`) | `x3d_doc_validate` checks the document alone. The installed `x3d validate --assets` checks its files |
| `ImportOptions::recompress` and `decoder` | `x3d_doc_import_file` keeps the model's own images. The installed `x3d import --recompress` rewrites them |
| `MeshBuildOptions::nurbsWeightMode` | Premultiplied control points, as the X3D standard gives them |
| `SessionOptions::disNetwork` and `disOptions` | DIS nodes stay standalone; the feed carries their PDU visuals |
| `SessionOptions::hostCapabilities` | `x3d_doc_profile_shortfalls` before `x3d_session_create` |
| `ScriptSystem::setNativeMemoryLimit` | The [default cap](../subsystems/system-script.md#limits), 512 MiB, on what Scripts make the host hold |
| `X3DExecutionContext::setHeadPose` | `x3d_session_set_viewer_pose`, which replaces navigation instead of adding to it |
| `SoundSystem::setListener`, `setMovieAudioDecoder`, `setAudioInputOpener` and `setAudioOutputSink` | The scene's listener; movies are silent; the host plays what [`x3d_session_render_audio`](services.md#audio) returns |
| X3DRC server limits, audit trail, remote binding and stdio (`x3drc::ServerOptions`, `WebSocketOptions`) | [`x3d_session_x3drc_listen`](sessions.md#x3drc) uses the default limits on a loopback port. The installed `x3drc-serve` has options for them |
| Typed node classes, `sdk::forEachNode` and `sdk::readField<T>` | Lookup by DEF name, field descriptions and tagged values ([Node and field introspection](sessions.md#node-and-field-introspection)) |

## Field representations

`x3d_value.count` is one for an SF field and the number of elements for an
MF field. An empty MF value can have a NULL data pointer. The tag selects
the element type and required alignment of the array at `x3d_value.data`.

| X3D field types | Array element type | Entries per X3D element |
|---|---|---|
| SF/MFBool | `uint8_t` | 1, with values 0 or 1 |
| SF/MFInt32 | `int32_t` | 1 |
| SF/MFFloat | `float` | 1 |
| SF/MFDouble, SF/MFTime | `double` | 1 |
| SF/MFString | `x3d_string` | 1, with a byte count that preserves embedded NULs |
| SF/MFVec2f, Vec3f, Vec4f | `float` | 2, 3, or 4 in coordinate order |
| SF/MFVec2d, Vec3d, Vec4d | `double` | 2, 3, or 4 in coordinate order |
| SF/MFColor, ColorRGBA | `float` | 3 or 4 in channel order |
| SF/MFRotation | `float` | 4 in axis-angle order |
| SF/MFQuaternion | `double` | 4 in x, y, z, w order |
| SF/MFMatrix3f, Matrix4f | `float` | 9 or 16 in row-major order |
| SF/MFMatrix3d, Matrix4d | `double` | 9 or 16 in row-major order |
| SF/MFEnum | `x3d_string` | 1 per token; a write with a token the field does not define fails with `X3D_ERR_ARGUMENT` |
| SF/MFImage | `x3d_image` | 1: `width`, `height`, `components` (1 to 4, or 0 for an empty image) and `width * height * components` pixel bytes, rows from the bottom up; a size that overflows is `X3D_ERR_LIMIT` |

Every other float or double matrix in the header, inside a struct or as an
argument, is column-major.

SFNode and MFNode values do not cross the field calls: walk and edit node
fields with [the session edit calls](sessions.md#editing-a-running-scene).

## Ownership and threading

| Object or view | Lifetime and threading |
|---|---|
| Document | Free with `x3d_doc_free` or transfer via `x3d_session_create`. A rejected argument or missing feature leaves it usable; once construction starts, creation clears `*doc` even on failure. Serialize access to each document. |
| Tileset | Tick and destroy from any thread, one call at a time; a call that meets another thread's call gets `X3D_ERR_BUSY`. The controller copies the inputs. Keep both handlers and their user data alive until destruction. A handler that ticks or destroys its own tileset gets `X3D_ERR_BUSY`. |
| Tile selection | Owned by the caller across ticks and tileset destruction. Its strings last until `x3d_tile_selection_free`. Documents obtained from it can outlive it. |
| Session | Any thread may call, one at a time: the host synchronizes hand-overs ([ADR-0125](../../explanation/decisions/0125-caller-synchronized-sessions.md)). A call that meets another thread's call in progress gets `X3D_ERR_BUSY`; a callback re-enters on its own thread. `x3d_session_destroy` works from any thread while no call is in progress, and returns `X3D_ERR_BUSY` from inside one. Audio rendering follows the same rule, so a host that pulls audio on a device thread serializes it with its ticks. |
| Node | Borrowed from its session. Handles for an IMPORT alias whose binding is gone or replaced return `X3D_ERR_DETACHED`. Destroying the session ends the lifetime of all its handles. |
| Names and strings | Type and field names last until their session or document is freed. DEF names, descriptions and ROUTE names last until the next tick or edit. Strings of an owned result last until that result is freed. |
| Listener | The caller owns `user` and keeps it alive while the registration can run. Callback arguments last through the callback, including nested API calls. Callbacks run and return normally on the ticking thread. |
| Diagnostics, buffers, field values, meshes, deltas, materials, shader programs, lights, environments, projector, EnvironmentLight and generated cube map lists, particles, volumes, splats | Owned by the caller. Free each with its matching release function. Views remain valid until that result is freed, including across ticks and session destruction. A caller may hand an owned result to another thread after synchronizing the transfer. |
| Cancel | The caller frees it after every load and session that names it has finished. `x3d_cancel_request` and `x3d_cancel_reset` may run on any thread. |
| Resource handler `user` | The caller keeps it alive through `x3d_doc_load_memory` and for the life of a session given the handler. The handler runs on the thread inside the call that needs the bytes. |
| Browser request views | Every view in an `x3d_browser_request`, `world` included, lasts only through the callback. The document `x3d_world_document` returns is the caller's. |
| RenderedTexture views | `urls` and `base_url` from `x3d_session_rendered_texture_at` belong to the session and last until its next call of that function, `x3d_session_rendered_texture_camera` or `x3d_session_rendered_texture_environment`. |
| Last-error text | Thread-local, up to 1,023 bytes plus a terminating NUL. Copy it before the next status-returning call completes on the same thread. |

Release functions accept NULL. Outputs that receive an owned result must
refer to an empty slot or uninitialized storage. Release the previous result
before reusing its slot.

Disconnect [X3DRC](sessions.md#x3drc) or destroy listening sessions before
exit or unloading the library so their I/O threads stop. Other live handles
are leaked at process exit. The library runs no handle teardown then. The `x3d_c_exit_leak` behavior test (also
run under ASan and UBSan) and the Python binding test cover this.

## Status codes and version

All fallible calls return an `x3d_status`. A successful call clears
`x3d_last_error()`. A failed call sets it to a diagnostic message. Caller
logic can branch on the status code. C++ exceptions are contained within
the adapter.

| Status | Meaning |
|---|---|
| `X3D_OK` | Operation completed. |
| `X3D_ERR_ARGUMENT` | Missing or malformed argument, including a node from another session. |
| `X3D_ERR_IO` | The named file could not be opened or read. |
| `X3D_ERR_PARSE` | Input could not be parsed. |
| `X3D_ERR_LIMIT`, `X3D_ERR_MEMORY` | A resource limit or allocation failure prevented the operation. |
| `X3D_ERR_NOT_FOUND`, `X3D_ERR_DETACHED` | A name, index, or ID is missing, or a node handle's binding has detached. |
| `X3D_ERR_TYPE` | The value tag differs from the supported field's type. |
| `X3D_ERR_NOT_WRITABLE`, `X3D_ERR_NOT_READABLE` | The field's access disallows the operation, or the field has no stored value to read. |
| `X3D_ERR_UNSUPPORTED` | The field type or operation on that type is outside the C API, audio rendering was called with audio disabled, `scripts` was requested from a library built without an engine, `script_host` from one built without external Script hosts, or room input was submitted to a session loaded without extensions. |
| `X3D_ERR_BUSY` | A callback attempted to tick, extract, render audio, or destroy its own session, the shader validator made a session call, or another thread called while a call was in progress. Value 11, formerly `X3D_ERR_THREAD`, is retired. |
| `X3D_ERR_INTERNAL` | Unexpected SDK or adapter failure. |
| `X3D_ERR_SESSION_FAILED` | A previous tick, extraction or audio render failed after it started. Only `x3d_session_failure`, `x3d_session_x3drc_disconnect` and destruction are available. The message ends with the first failure's text, and `x3d_session_failure` returns its status and text. |
| `X3D_PENDING` | The resource handler answered PENDING for an EXTERNPROTO the document needs. No document is returned; load again once the bytes arrive. |
| `X3D_ERR_CANCELLED` | An `x3d_cancel` was requested or `timeout_seconds` passed. The session stays usable. |

`X3D_C_API_VERSION` is the header's ABI major. `x3d_abi_version()` reports
the linked library's ABI major, and the shared library's `SOVERSION`
(`libx3d_c.so.7`) and ELF symbol version (`X3D_C_7`) are the same number. The
shared library exports exactly the functions the header declares, listed in
`adapters/c_api/x3d_c.map`. Functions that only read a session take
`const x3d_session *`.

`X3D_C_API_MINOR` counts the additive changes within a major and restarts at 0
with each major. `x3d_abi_minor()` reports the linked library's minor. A host
that calls a function added in minor N checks `x3d_abi_minor() >= N` first. The
header comment of each added function names its minor.

`x3d_get_build_info` fills an `x3d_build_info`: ABI major and minor, the SDK release, the Script engine and
physics backend names, and `X3D_FEATURE_*` bits for a linked Script engine,
external Script hosts, physics, SDK extensions, Draco glTF decoding and X3DRC.

`adapters/c_api/abi/x3d_c_layout.json` records, for LP64 targets, the minor,
the declared functions, and the size, alignment and member offsets of every
public struct. `scripts/c_abi_layout.py` (run by `tests/test_c_api_layout.py`)
compares the header with that record.

| Change | Needs |
|---|---|
| New function, enumerator or struct, or members appended to a struct that can [grow](#struct-growth) | A higher `X3D_C_API_MINOR`, then `--update` |
| Any other change to a recorded struct, or a removed struct or function | A new major, then `--update` |

## Struct growth

Structs grow within a major by members appended at the end
([ADR-0131](../../explanation/decisions/0131-c-abi-7.md)). How the two sides
agree on the size depends on who fills the struct:

| Struct | Rule |
|---|---|
| Filled by the library (`x3d_item_info`, `x3d_mesh_data`, ...) | The call takes the host's size last: `x3d_session_item_info(session, id, &info, sizeof info)`. The library writes the members that fit and zeroes the rest, so a member it does not know reads 0. On failure the whole size is zeroed. |
| `x3d_pick_hit` arrays | `hit_size` is the array stride, under the same rule |
| Filled by the host (`x3d_load_options`, `x3d_view`, ...) | `struct_size` is the first member. A member left zero, or past that size, keeps its default. A size under 4 is `X3D_ERR_ARGUMENT` |
| Passed to a host callback to read (`x3d_anchor_activation`, `x3d_browser_request`, `x3d_glyph_request`, `x3d_external_geometry_request`) | May grow at the end |
| `x3d_string`, `x3d_buffer`, `x3d_value`, `x3d_image`, `x3d_item_ids`, `x3d_bounds`, `x3d_view_eye`, `x3d_ray`, `x3d_pick_step`, `x3d_packed_attribute` | Never change |

## Majors

| Major | Change |
|---|---|
| 2 | Fields added to `x3d_texture_data`, `x3d_material_data` and `x3d_session_options`, and the resource handler |
| 3 | `refresh_generation`, `border_width`, `texture_priority`, `texture_compression`, the MultiTexture `multi_source`, `multi_function`, `multi_color` and `multi_alpha`, and `components` appended to `x3d_texture_data`; `vertex_attribute_count`, `fog_depths` and `color_alpha` to `x3d_mesh_data`; `back_material_constraint_met` to `x3d_material_data`; `X3D_ALPHA_AUTO` in `x3d_alpha_mode` (it was reported as OPAQUE); the shader calls |
| 4 | `layer` and `target` appended to `x3d_environment_light_data` |
| 5 | [3D Tiles](tiles.md), item metadata and feature property lookup; `x3d_camera_data.far_limited` and `x3d_tile_view.clip_depth`; `point_sprite` appended to `x3d_material_data` and `world_to_falloff` to `x3d_light_data`; the point-sprite texture matrix in `x3d_texture_data.generated_transform` |
| 6 | `far_limited` at byte offset 96 for reverse-Z projection: `x3d_camera_data` grew from 96 to 100 bytes and `x3d_layer_data` from 120 to 124, and `write` in `x3d_rendered_texture_data` moved from offset 120 to 124. None of these structs has a leading `struct_size`, so native clients rebuild and bindings regenerate |
| 7 | One form of each load, create, view, visibility, snapshot, delta and pick call; [struct growth](#struct-growth); placement facts in `x3d_item_info`; `x3d_resource_reply`; column-major matrices; `_at` names. [ADR-0131](../../explanation/decisions/0131-c-abi-7.md) maps each old call to its replacement |

## Related

- [Use x3d-cpp from C](../../how-to/use-x3d-cpp-from-c.md)
- [ADR-0089: C API ABI](../../explanation/decisions/0089-c-api-abi.md) and
  [ADR-0122: API roles](../../explanation/decisions/0122-api-roles.md)
- [Python C API binding](../subsystems/python-c-api.md)
