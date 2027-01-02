---
title: C API
summary: "Build and link the C ABI, find which page covers each host feature, and look up field layouts, struct growth and ABI versions."
tags: [reference, c-api, sdk]
updated: 2026-12-25
related:
  - calling-rules.md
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
| `x3d_c.pc`, module `CX3D` | Installed | The same shared library for [pkg-config](../../how-to/use-x3d-cpp-from-c.md#build-without-cmake) and [Swift](../../how-to/use-x3d-cpp-from-c.md#import-it-in-swift) |
| `x3d_cpp::c_api_static` | Build tree only (`add_subdirectory`) | Static archive; the consumer links it with a C++ linker |

`cmake --install` needs `X3D_CPP_SHARED_NODES=OFF`, as in the `install`
preset, which also turns on X3DRC, external Script hosts and the extensions
([what an install holds](../../how-to/build-and-install.md#install-the-c-library-and-the-tools)).
To start, follow [Run your first scene from C](../../tutorials/first-scene-c.md);
[Use x3d-cpp from C](../../how-to/use-x3d-cpp-from-c.md) covers interaction and editing.
The comments in `x3d_c.h` state the errors, ownership and limits of each call
and struct member.

| Page | Covers |
|---|---|
| [Calling rules](calling-rules.md) | Ownership and lifetimes, threads, what each callback may call, status codes, default limits |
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
| Document load, validation and writers | `x3d/document.hpp`: `loadDocument`, `validate`, writers, `WriterOptions::seeResourceUrls` | `x3d_doc_load_memory`, `x3d_doc_validate`, `x3d_doc_write`, `x3d_doc_write_with`, `x3d_doc_resource_urls` | [Documents](documents.md) |
| Hints about valid content without effect | `sceneHints` | `x3d_session_hints` | [Documents](documents.md#documents-and-diagnostics) |
| Model import | `x3d/import.hpp`: `importFile`, `importGltf`, `importSplats` | `x3d_doc_import_file`, `x3d_doc_import_gltf`, `x3d_doc_import_splats` | [Documents](documents.md) |
| Document metadata | `X3DDocument::head` | `x3d_doc_meta_count`, `x3d_doc_meta_at` | [Documents](documents.md) |
| Profile and version fit | `fittingProfile`, `profileShortfalls`, `requiredVersion` | `x3d_doc_fitting_profile`, `x3d_doc_profile_shortfalls`, `x3d_doc_required_version` | [Documents](documents.md) |
| Sessions and ticks | `x3d/session.hpp`: `RuntimeSession::create`, `tick` | `x3d_session_create`, `x3d_session_tick` | [Sessions](sessions.md) |
| Loopback X3DRC | `x3drc::Server`, `WebSocketListener` | `x3d_session_x3drc_listen`, `x3d_session_x3drc_listen_text`, `x3d_session_x3drc_disconnect` | [Sessions](sessions.md#x3drc) |
| Tick phase timings | `RuntimeSession::tick` with `TickTimings` | `x3d_session_tick_timed` | [Sessions](sessions.md) |
| Node names and paths | `RuntimeSession::findDef`, `pathOf`, `findByPath`, `formatNodePath`, `parseNodePath` | `x3d_session_find_def`, `x3d_session_node_path`, `x3d_session_find_path` | [Sessions](sessions.md) |
| Scene outline | `RuntimeSession::outline` | `x3d_session_outline`, `x3d_outline_count`, `x3d_outline_at` | [Sessions](sessions.md#outline) |
| Live scene edits | `RuntimeSession::childNodes`, `createNodes`, `insertNode`, `removeNode`, `editScene`, `addRoute`, `removeRoute` | `x3d_session_children`, `x3d_session_child_at`, `x3d_session_create_nodes`, `x3d_session_create_diagnostics`, `x3d_session_insert`, `x3d_session_remove`, `x3d_session_edit`, `x3d_session_add_route`, `x3d_session_remove_route` | [Sessions](sessions.md#editing-a-running-scene) |
| Movies | `SceneExtractor::movies`, `MovieDecoder`, `SoundSystem::setMovieTrack` | `x3d_session_movie_at`, `x3d_movie_open`, `x3d_movie_frame_at`, `x3d_session_set_movie` | [Render feed](render-feed.md#movies) |
| Microphones and streams | `SoundSystem::setAudioInputOpener` | `x3d_session_options.audio_input_handler` | [Services](services.md#audio) |
| The running scene as text | `RuntimeSession::writeScene` | `x3d_session_write` | [Sessions](sessions.md#editing-a-running-scene) |
| Inline and Anchor load reports | `RuntimeSession::newInlineWarnings`, `anchorDiagnostics` | `x3d_session_inline_diagnostics`, `x3d_session_anchor_diagnostics` | [Sessions](sessions.md) |
| ROUTE binding report | `RuntimeSession::routes` | `x3d_session_route_report` | [Sessions](sessions.md) |
| Tracked viewer pose | `X3DExecutionContext::setViewerWorldPose`, `clearViewerWorldPose` | `x3d_session_set_viewer_pose` | [Sessions](sessions.md#interaction) |
| Room and device input | `ext::installCaveInput`, `CaveInputSystem::submit`, `warnings` | `x3d_load_options.extensions`, `x3d_session_submit_room_frame`, `x3d_session_room_diagnostics` | [Sessions](sessions.md#room-and-device-input) |
| Viewpoint order | `X3DExecutionContext::sceneViewpoints` | `x3d_session_viewpoint_count`, `x3d_session_viewpoint_at`, `x3d_session_bind_viewpoint` | [Sessions](sessions.md#interaction) |
| First, last, next and previous viewpoint | `X3DExecutionContext::stepViewpoint` | `x3d_session_change_viewpoint` | [Sessions](sessions.md#interaction) |
| Analog move and look, a turn by radians | `NavigationSystem::setMove`, `setLook`, `lookDelta` | `x3d_session_nav_move`, `x3d_session_nav_look`, `x3d_session_nav_look_delta` | [Sessions](sessions.md#interaction) |
| Description, browser options and rendering properties | `X3DExecutionContext::browser`, `SessionOptions::browser` | `x3d_session_description`, `x3d_session_set_browser_option`, `x3d_session_set_rendering_properties` | [Services](services.md#the-browser-object) |
| Requests made by autoRefresh | `extract::RefreshScope::current` | `x3d_resource_reply_refresh` | [Documents](documents.md#resource-handler) |
| Limits of documents loaded at run time | `SessionOptions::parseLimits` | `x3d_load_options` of the session's document | [Documents](documents.md#load-options-and-cancel) |
| Physics clock and capacity, Script and extraction limits, tessellation, voice count | `PhysicsOptions`, `JoltOptions`, `ScriptEngine`, `MeshBuildOptions`, `SoundSystem::setMaxVoices` | `x3d_session_options` | [Sessions](sessions.md#session-options) |
| A window's pointer | `RuntimeSession::setPointer` | `x3d_session_set_window_pointer` | [Sessions](sessions.md#interaction) |
| The nodes of a placement | `RuntimeSession::itemPath` | `x3d_session_item_path` | [Sessions](sessions.md#selecting-placements) |
| Pointer rays per layer | `X3DExecutionContext::setPointerLayerRays` | `x3d_session_set_layer_rays` | [Sessions](sessions.md#interaction) |
| Move the viewer in a held scene | `X3DExecutionContext::advanceViewer` | `x3d_session_advance_viewer` | [Sessions](sessions.md#interaction) |
| View an object, level view, speed factor, collision off, orbit the scene | `NavigationSystem::viewObject`, `levelView`, `setSpeedScale`, `setCollision`, `setOrbitScene` | `x3d_session_nav_view_object`, `x3d_session_nav_level`, `x3d_session_set_nav_speed`, `x3d_session_set_nav_collision`, `x3d_session_set_nav_orbit_scene` | [Sessions](sessions.md#interaction) |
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
| Scene GLSL for WebGPU, wgpu and Vulkan | `translateShader`, `shaderUniformData` | `x3d_shader_translate`, `x3d_session_shader_uniforms` | [Render feed](render-feed.md#translated-programs) |
| Check shaders again | `RuntimeSession::revalidateShaders` | `x3d_session_revalidate_shaders` | [Render feed](render-feed.md#shader-programs) |
| Shader uniform types | `uniformFieldType` | `x3d_shader_field_at` | [Render feed](render-feed.md#shader-programs) |
| Text shaped by the host | `MeshBuildOptions::fontShaper` | `x3d_session_options.text_handler` | [Render feed](render-feed.md#shaped-lines) |
| Fonts a scene brings along | `SceneExtractor::fontLibraries` | `x3d_session_font_library_count`, `x3d_session_font_library_at` | [Render feed](render-feed.md#fonts-of-the-scene) |
| Splat attributes | `drawSplats` input in the CPU renderer | `x3d_session_item_splats`, `x3d_splats_view`; [linear blending](../../explanation/decisions/0120-linear-splat-blending.md) is renderer policy | [Render feed](render-feed.md) |
| Splat level of detail | `SplatHierarchy`, `selectSplats`, `splatLodRows` | `x3d_splats_cut`, `x3d_splats_parents`, `x3d_splats_lod_rows` | [Render feed](render-feed.md) |
| Host document adaptation | Asset document resolvers, `ext::install`, `MeshBuildOptions::externalGeometryResolver` | `x3d_doc_load_memory`, `resource_handler`, `extensions`, `external_geometry` | [Host document adaptation](render-feed.md#host-document-adaptation) |
| External geometry | `ext::install`, `MeshBuildOptions::externalGeometryResolver`, `PackedMesh` | `x3d_load_options.extensions`, `x3d_session_options.external_geometry`, `x3d_session_item_mesh` | [Render feed](render-feed.md#external-geometry) |
| glTF export | `writeGlb` | `x3d_session_write_glb` | [Render feed](render-feed.md) |
| 3D Tiles in a running scene | `x3d::tiles::frameOf`, `placedDocumentOf`, `x3d::runtime::ManagedChildren` | `x3d_tileset_frame_of`, `x3d_session_show_tiles` | [3D Tiles](tiles.md#tiles-in-a-running-scene) |
| 3D Tiles projections and documents | `x3d::tiles::Tileset::tick`, `View::worldToClip`, `depth`, `tiles::documentOf` | `x3d_tileset_tick`, `x3d_tile_view.world_to_clip`, `clip_depth`, `x3d_tile_selection_document` | [3D Tiles](tiles.md) |
| Rigid-body state | `PhysicsSystem::bodyState` | `x3d_session_body_state` | [Services](services.md#rigid-body-physics) |
| Rigid-body contacts and their strength | `PhysicsOptions::reportContacts`, `PhysicsSystem::contacts` | `x3d_session_options.report_contacts`, `x3d_session_contact_count`, `x3d_session_contact_at` | [Services](services.md#contacts) |
| H-Anim name tables, mass and IK | `standardJointNames`, `humanoidMassProperties`, `solveJointChainIK` | `x3d_hanim_name_at`, `x3d_session_hanim_mass`, `x3d_session_hanim_ik` | [Services](services.md#h-anim) |

## C++ SDK features without a C entry point

The C ABI reaches every host-facing feature except the ones below, which take
or return C++ types and stay in the C++ SDK
([ADR-0122](../../explanation/decisions/0122-api-roles.md)):

| C++ SDK feature | What a C host has |
|---|---|
| Host-implemented `ScriptEngine`, `PhysicsBackend`, `AudioBackend`, `TextureResolver` and `GeoProjection` | The backends linked into the library (`x3d_build_info.script_engine` and `physics_backend`, `enable_audio`), an out-of-process Script host (`x3d_script_host`), and the resource, texture decoder, glyph and shader callbacks in `x3d_session_options` |
| [`NativePhysics`](../subsystems/physics-jolt.md#native-world-queries): segment casts, linear closing speeds and joint reactions of a world the host steps itself | None: a C host has no physics world of its own. A session reports [contacts](services.md#contacts) and body states |
| Host-registered `System` objects and extension nodes (`x3d/ext.hpp`) | No native class registration. For foreign geometry, see [host document adaptation](render-feed.md#host-document-adaptation). |
| `loadFile` with a `confineRoot` above the file's directory | `x3d_doc_load_file` reads includes only under the file's own directory. To read `../` urls, load from memory with a `resource_handler` |
| `CanonicalXmlWriter` | The installed `x3d canonicalize` writes canonical XML |
| `ValidateOptions` (`fileHeader`, `resourceResolver`, `assetFiles`) | `x3d_doc_validate` checks the document alone. The installed `x3d validate --assets` checks its files |
| `ImportWarning::content`, `effect` and `count` | The text of each warning in `x3d_diagnostics`. The installed `x3d import --report` writes all of it as JSON |
| `ImportOptions::recompress` and `decoder` | `x3d_doc_import_file` keeps the model's own images. The installed `x3d import --recompress` rewrites them |
| `MeshBuildOptions::nurbsWeightMode` | Premultiplied control points, as the X3D standard gives them |
| `SessionOptions::disOptions`, and a `disNetwork` other than UDP | [`dis_handler`](services.md#dis) opens UDP with the default options |
| `SessionOptions::hostCapabilities` | `x3d_doc_profile_shortfalls` before `x3d_session_create` |
| `ScriptSystem::setNativeMemoryLimit` | The [default cap](../subsystems/system-script.md#limits), 512 MiB, on what Scripts make the host hold |
| `X3DExecutionContext::setHeadPose` | `x3d_session_set_viewer_pose`, which replaces navigation instead of adding to it |
| `sessionView`, `aimAtNode`, `aimAtPoint` | The installed `x3d render` draws a picture and `x3d run` clicks a node by name. A host with a window sends its own pointer rays |
| `SoundSystem::setListener` and `setAudioOutputSink` | The scene's listener; the host plays what [`x3d_session_render_audio`](services.md#audio) returns |
| X3DRC server limits, audit trail, remote binding and stdio (`x3drc::ServerOptions`, `WebSocketOptions`) | [`x3d_session_x3drc_listen`](sessions.md#x3drc) uses the default limits on a loopback port, and draws no pictures for `view.render`. `pointer.click` works in a session with pointing sensors. The installed `x3drc-serve` has options for them |
| `RuntimeSession::authored`, which has the ROUTEs and hides PROTO bodies | [`x3d_session_outline`](sessions.md#outline) and `x3d_session_child_at` for the nodes. Over [X3DRC](sessions.md#x3drc), `scene.tree` and `scene.routes` |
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

## Versions

`X3D_C_API_VERSION` is the header's ABI major. `x3d_abi_version()` reports
the linked library's ABI major, and the shared library's `SOVERSION`
(`libx3d_c.so.7`) and ELF symbol version (`X3D_C_7`) are the same number. The
shared library exports exactly the functions the header declares, listed in
`adapters/c_api/x3d_c.map`. A build with shared runtime libraries, which cannot be
installed, also exports C++ type information. Functions that only read a session take
`const x3d_session *`.

`X3D_C_API_MINOR` counts the additive changes within a major and restarts at 0
with each major. `x3d_abi_minor()` reports the linked library's minor. A host
that calls a function added in minor N checks `x3d_abi_minor() >= N` first.
[Minors of major 7](#minors-of-major-7) lists what each one added.

`x3d_get_build_info` fills an `x3d_build_info`: ABI major and minor, the SDK
release, the Script engine and physics backend names, and `X3D_FEATURE_*` bits for a linked Script engine,
external Script hosts, physics, SDK extensions, Draco glTF decoding, X3DRC,
movies and DIS.

`adapters/c_api/abi/x3d_c_layout.json` records, for LP64 targets, the minor,
the declared functions, and the size, alignment and member offsets of every
public struct. `scripts/c_abi_layout.py` (run by `tests/test_c_api_layout.py`)
compares the header with that record.

| Change | Needs |
|---|---|
| New function, enumerator or struct, or members appended to a struct that can [grow](#struct-growth) | A higher `X3D_C_API_MINOR`, then `--update` |
| Any other change to a recorded struct, or a removed struct or function | A new major, then `--update` |
| A renamed constant with the same value | Neither: hosts change their source, and built ones keep working |

## Constants

The constants of an enumeration share a prefix that no other enumeration's
constants have, such as `X3D_ITEM_KIND_MESH` and `X3D_ITEM_ROLE_VISUAL`.
`x3d_status` (`X3D_OK`, `X3D_PENDING`, `X3D_ERR_*`) and `x3d_field_type`
(`X3D_SF*`, `X3D_MF*`) have more than one. `tests/test_c_api_layout.py` checks
the rule.

Each enumeration is a type of its own, 32 bits wide. What a compiler says about
a constant of another one, such as `x3d_item_info.role` against
`X3D_ITEM_KIND_MESH`:

| Compiler | Assignment or argument | Comparison |
|---|---|---|
| C++ | Error | Warning by default |
| C, GCC | Warning with `-Wextra` | Warning with `-Wall` |
| C, Clang | Warning by default | None |

C++ also rejects a plain integer: write `x3d_nav_mode(value)`. Every 32-bit value is
valid in these types, and a newer library may give one the header does not name,
so a `switch` needs a `default`. A C compiler that shrinks enumerations
(`-fshort-enums`) cannot compile the header.

The bit sets `x3d_feature`, `x3d_interaction` and `x3d_modifiers` and the 16-bit
`x3d_component_type` are integers.

## Struct growth

Structs grow within a major by members appended at the end
([ADR-0131](../../explanation/decisions/0131-c-abi-7.md)). How the two sides
agree on the size depends on who fills the struct:

| Struct | Rule |
|---|---|
| Filled by the library (`x3d_item_info`, `x3d_mesh_data`, ...) | The call takes the host's size last: `x3d_session_item_info(session, id, &info, sizeof info)`. The library writes the members that fit and zeroes the rest, so a member it does not know reads 0. On failure the whole size is zeroed. |
| `x3d_pick_hit` arrays | `hit_size` is the array stride, under the same rule |
| Filled by the host (`x3d_load_options`, `x3d_view`, ...) | `struct_size` is the first member. A member left zero, or past that size, keeps its default. A size under 4 is `X3D_ERR_ARGUMENT` |
| Passed to a host callback to read (`x3d_anchor_activation`, `x3d_browser_request`, `x3d_glyph_request`, `x3d_text_request`, `x3d_external_geometry_request`) | May grow at the end |
| Passed to a callback with its size (`x3d_audio_input_request`, `x3d_dis_request`) | May grow at the end. `request_size` is the library's `sizeof`, so a member past it is absent |
| `x3d_string`, `x3d_buffer`, `x3d_value`, `x3d_image`, `x3d_item_ids`, `x3d_bounds`, `x3d_view_eye`, `x3d_ray`, `x3d_pick_step`, `x3d_packed_attribute`, `x3d_browser_option`, `x3d_text_quad` | Never change |

## Majors

| Major | Change |
|---|---|
| 2 | Fields added to `x3d_texture_data`, `x3d_material_data` and `x3d_session_options`, and the resource handler |
| 3 | `refresh_generation`, `border_width`, `texture_priority`, `texture_compression`, the MultiTexture `multi_source`, `multi_function`, `multi_color` and `multi_alpha`, and `components` appended to `x3d_texture_data`; `vertex_attribute_count`, `fog_depths` and `color_alpha` to `x3d_mesh_data`; `back_material_constraint_met` to `x3d_material_data`; `X3D_ALPHA_AUTO` in `x3d_alpha_mode` (it was reported as OPAQUE); the shader calls |
| 4 | `layer` and `target` appended to `x3d_environment_light_data` |
| 5 | [3D Tiles](tiles.md), item metadata and feature property lookup; `x3d_camera_data.far_limited` and `x3d_tile_view.clip_depth`; `point_sprite` appended to `x3d_material_data` and `world_to_falloff` to `x3d_light_data`; the point-sprite texture matrix in `x3d_texture_data.generated_transform` |
| 6 | `far_limited` at byte offset 96 for reverse-Z projection: `x3d_camera_data` grew from 96 to 100 bytes and `x3d_layer_data` from 120 to 124, and `write` in `x3d_rendered_texture_data` moved from offset 120 to 124. None of these structs has a leading `struct_size`, so native clients rebuild and bindings regenerate |
| 7 | One form of each load, create, view, visibility, snapshot, delta and pick call; [struct growth](#struct-growth); placement facts in `x3d_item_info`; `x3d_resource_reply`; column-major matrices; `_at` names. [ADR-0131](../../explanation/decisions/0131-c-abi-7.md) maps each old call to its replacement |

### Minors of major 7

What each minor added. A struct that came with a call is not listed.

| Minor | Added | Page |
|---|---|---|
| 1 | `x3d_render_changes.replacement` and the `X3D_REPLACEMENT_*` reasons | [Render feed](render-feed.md#changes-meshes-and-textures) |
| 2 | `x3d_session_set_layer_rays`, `x3d_session_invalidate_text`; `x3d_load_options.max_cloned_field_bytes`; the Script, physics, tessellation, walk and voice members of `x3d_session_options` | [Sessions](sessions.md#session-options) |
| 3 | `x3d_doc_import_splats` | [Documents](documents.md#documents-and-diagnostics) |
| 4 | `x3d_splats_cut`; `x3d_splat_data.positions` | [Render feed](render-feed.md#render-feed) |
| 5 | `x3d_splats_parents`, `x3d_splats_lod_rows`; `extents`, `reaches` and `leaves` of `x3d_splat_data` | [Render feed](render-feed.md#render-feed) |
| 6 | `x3d_session_projected_light_revisions` | [Render feed](render-feed.md#render-feed) |
| 7 | `x3d_session_item_order` | [Render feed](render-feed.md#render-feed) |
| 8 | `x3d_session_options.max_scene_vertices` | [Sessions](sessions.md#session-options) |
| 9 | `x3d_shader_translate`, `x3d_shader_stage_translate`, the `x3d_shader_translation_*` calls, `x3d_session_shader_uniforms`, `x3d_session_revalidate_shaders`; `X3D_SHADER_CHECK_PENDING` | [Render feed](render-feed.md#translated-programs) |
| 10 | `x3d_session_description`, `x3d_session_set_description`, `x3d_session_browser_option`, `x3d_session_set_browser_option`, `x3d_session_set_rendering_properties`, `x3d_session_change_viewpoint`, `x3d_session_nav_look`, `x3d_resource_reply_refresh`; `script_tick_budget_ms`, `browser_options` and `rendering_properties` of `x3d_session_options`; `refresh` of `x3d_texture_data` and `x3d_texture_pixels` | [Services](services.md#the-browser-object) |
| 11 | `x3d_session_movie_count`, `x3d_session_movie_at`, `x3d_session_set_movie`, `x3d_movie_open`, `x3d_movie_view`, `x3d_movie_frame_at`, `x3d_movie_free`; `x3d_texture_data.movie`; `X3D_FEATURE_MOVIES` | [Render feed](render-feed.md#movies) |
| 12 | `x3d_session_font_library_count`, `x3d_session_font_library_at`; `x3d_session_options.text_handler` | [Render feed](render-feed.md#shaped-lines) |
| 13 | `x3d_session_nav_view_object`, `x3d_session_set_nav_speed`, `x3d_session_set_nav_collision` | [Sessions](sessions.md#interaction) |
| 14 | `x3d_tileset_frame_of`, `x3d_session_show_tiles` | [3D Tiles](tiles.md#tiles-in-a-running-scene) |
| 15 | `x3d_session_outline`, `x3d_outline_count`, `x3d_outline_at`, `x3d_outline_free` | [Sessions](sessions.md#outline) |
| 16 | `x3d_doc_write_with`; `X3D_ENCODING_VRML97`, `X3D_DIAGNOSTIC_CATEGORY_OMITTED` | [Documents](documents.md#urls-of-a-written-document) |
| 17 | `x3d_session_dis_reopen`; `dis_handler` and `audio_input_handler` of `x3d_session_options`; `X3D_FEATURE_DIS` | [Services](services.md#dis) |
| 18 | `x3d_session_nav_level`; `def` and `pose` of `x3d_viewpoint_data` | [Sessions](sessions.md#interaction) |
| 19 | `x3d_session_options.start_time` | [Sessions](sessions.md#session-options) |
| 20 | `x3d_session_create_diagnostics` | [Sessions](sessions.md#editing-a-running-scene) |
| 21 | `x3d_session_edit` | [Sessions](sessions.md#editing-a-running-scene) |
| 22 | `x3d_doc_resource_urls` | [Documents](documents.md#documents-and-diagnostics) |
| 23 | `x3d_session_advance_viewer` | [Sessions](sessions.md#interaction) |
| 24 | `x3d_session_nav_look_delta` | [Sessions](sessions.md#interaction) |
| 25 | `x3d_session_write` | [Sessions](sessions.md#editing-a-running-scene) |
| 26 | `x3d_session_x3drc_listen_text` | [Sessions](sessions.md#x3drc) |
| 27 | `x3d_voxels_decode`, `x3d_voxels_view`, `x3d_voxels_free` | [Render feed](render-feed.md#volume-files) |
| 28 | `scope` in `x3d_glyph_request` and `x3d_text_request`, `scopes` and `scope_count` in `x3d_font_library_data` | [Render feed](render-feed.md#fonts-of-the-scene) |
| 29 | `x3d_last_error_line`; `line` in `x3d_diagnostic` and `x3d_resource_diagnostic` | [Documents](documents.md#lines-of-problems) |
| 30 | `x3d_mesh_texcoord_weights_at` | [Render feed](render-feed.md) |
| 31 | `x3d_session_contact_count`, `x3d_session_contact_at`; `x3d_session_options.report_contacts` | [Services](services.md#contacts) |
| 32 | `x3d_session_item_normal_frames`, `x3d_session_item_normal_frame_key`, `x3d_session_item_normal_frame_range` | [Render feed](render-feed.md#normal-map-frames) |
| 33 | `x3d_session_set_window_pointer`, `x3d_session_item_path` | [Sessions](sessions.md#interaction) |
| 34 | `x3d_session_children` | [Sessions](sessions.md#editing-a-running-scene) |
| 35 | `x3d_session_hints`; `X3D_DIAGNOSTIC_CATEGORY_HINT`, `X3D_DIAGNOSTIC_SEVERITY_HINT` | [Documents](documents.md#documents-and-diagnostics) |
| 36 | `x3d_session_set_nav_orbit_scene` | [Sessions](sessions.md#interaction) |
| 37 | `x3d_import_options.live_morphs` | [Documents](documents.md) |

## Related

- [Use x3d-cpp from C](../../how-to/use-x3d-cpp-from-c.md)
- [ADR-0089: C API ABI](../../explanation/decisions/0089-c-api-abi.md) and
  [ADR-0122: API roles](../../explanation/decisions/0122-api-roles.md)
- [Python API](../python-api.md) and its [C API binding](../subsystems/python-c-api.md)
- [Rust crate](../subsystems/rust-crate.md)
