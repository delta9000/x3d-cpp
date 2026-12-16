---
title: C API
summary: Look up the C ABI functions, field representations, ownership rules, and status codes.
tags: [reference, c-api, sdk]
updated: 2026-12-13
related:
  - ../how-to/use-x3d-cpp-from-c.md
  - ../explanation/decisions/0089-c-api-abi.md
  - ../explanation/decisions/0122-api-roles.md
---

# C API

Include `<x3d/x3d_c.h>` from C99 or C++. Set
`X3D_CPP_BUILD_C_API=ON` to build and install the adapter. The `dev` preset
enables it. The CMake package exports `x3d_cpp::c_api` and
`x3d_cpp::c_api_static`. A static consumer needs a C++ linker and the SDK
implementation libraries. On Windows, the shared adapter embeds the static SDK
runtime and exports only the C entry points. On other platforms,
`X3D_CPP_SHARED_NODES=ON` is the default and the shared adapter loads the SDK
runtime libraries beside it. With `X3D_CPP_SHARED_NODES=OFF`, the shared
adapter embeds the SDK implementation.

## Host feature coverage

The [host boundary decision](../explanation/decisions/0122-api-roles.md)
applies to each feature. The four focused headers in #514 redistribute the
existing `sdk.hpp` declarations. Including one of them changes which
declarations a C++ translation unit sees.

| Feature | C++ entry | C entry or scope |
|---|---|---|
| Host view volumes and eyes (#512) | `RuntimeSession::setViewVolumes`, `ViewEye` | `x3d_session_set_view_volumes`, `x3d_session_set_view_volumes_with_eyes` |
| Per-view LOD, Billboard and picking (#512) | `RuntimeSession::fullSnapshot`, `delta`, `pickAll` with a view index | `x3d_session_snapshot_view`, `x3d_session_delta_view`, `x3d_session_pick_view` |
| Per-view pixel dimensions (#522) | `RuntimeSession::setViewVolumes` with `ViewPixels` | `x3d_session_set_view_volumes_ex` with `pixels2` |
| Reverse-Z camera limits (#513) | `CameraDesc::nearPlane`, `farPlane`, `farLimited` | `x3d_camera_data.near_plane`, `far_plane`, `far_limited` from `x3d_session_camera`, `x3d_session_layer` and `x3d_session_rendered_texture`. The host chooses the projection. |
| Clip depth convention (#522) | `ClipDepth` in `setViewVolumes` | `x3d_session_set_view_volumes_ex` takes `X3D_CLIP_GL` or `X3D_CLIP_ZERO_TO_ONE` |
| Tile projections (#522) | `x3d::tiles::Tileset::tick`, `View::worldToClip` and `depth` | `x3d_tileset_tick` with `x3d_tile_view.world_to_clip` and `clip_depth` |
| Indexed pixel picking through host views (#523) | `RuntimeSession::pickPixel`, `cameraRay` | `x3d_session_pick_pixel` |
| Pan and fit across host views (#523) | `NavigationSystem::pan`, `viewAll`, LOOKAT | `x3d_session_nav_pan`, `x3d_session_nav_view_all`, `x3d_session_set_nav_mode` and pointer input use registered views |
| Material texture channels | `clampTextureChannels` | `x3d_session_item_material` applies the mesh coordinate-set limit before copying textures. |
| Shader uniform types | `uniformFieldType` | `x3d_shader_field` exposes the mapped uniform value. |
| Selected tile documents | `tiles::documentOf` | `x3d_tile_selection_document` |
| Viewpoint order | `X3DExecutionContext::sceneViewpoints` | `x3d_session_viewpoint_count`, `x3d_session_viewpoint` and `x3d_session_bind_viewpoint` share indices. |
| [Placement identity](subsystems/extract-deltas.md#placement-identity) | `RenderItemId` | `x3d_delta_view` exposes placement IDs. `x3d_pick_hit.item_id` refers to the last extraction. |
| Placement visibility for host views | `SceneExtractor::visiblePlacements` | `x3d_session_visible_items` (one bit per view, up to 16; see [ADR-0123](../explanation/decisions/0123-placement-visibility.md)) |
| Reverse-Z and off-axis projections | `reverseProjection`, `offAxisProjection`, `reverseOffAxisProjection`, `offAxisView` | `x3d_reverse_projection`, `x3d_off_axis_projection` |
| VisibilitySensor fallback diagnostic (#523) | `X3DExecutionContext::drawViewEye` | `x3d_session_snapshot_view` and `x3d_session_delta_view` warn once per session on stderr when a nonzero view is requested without registered volumes. |
| Environment light texture stages (#507) | `EnvironmentLightDesc::diffuseTexture` and `specularTexture` | `x3d_environment_lights_texture_stage` |
| Linear splat blending (#517) | `drawSplats` in the CPU renderer | `x3d_session_item_splats` and `x3d_splats_view` supply attributes. [Linear blending](../explanation/decisions/0120-linear-splat-blending.md) is renderer policy with no SDK switch. |
| Splat LOD (#518) | CPU `--splat-lod` and [browser LOD](examples/web.md) | `x3d_session_item_splats` supplies full detail. The [LOD budget](../explanation/decisions/0121-splat-lod.md) belongs to the renderer. |
| Node paths | `RuntimeSession::pathOf`, `findByPath`, `formatNodePath`, `parseNodePath` | `x3d_session_node_path`, `x3d_session_find_path` |
| Rigid-body state | `PhysicsSystem::bodyState` | `x3d_session_body_state` |
| Inline and Anchor load reports | `RuntimeSession::newInlineWarnings`, `anchorDiagnostics` | `x3d_session_inline_diagnostics`, `x3d_session_anchor_diagnostics` |
| Document header (#514) | `x3d/document.hpp`, `loadDocument`, `validate`, writers | `x3d_doc_load_memory`, `x3d_doc_validate`, `x3d_doc_write` |
| Session header (#514) | `x3d/session.hpp`, `RuntimeSession::create`, `tick` | `x3d_session_create_with_options`, `x3d_session_tick` |
| Extraction header (#514) | `x3d/extract.hpp`, `SceneExtractor::delta` | `x3d_session_delta`, `x3d_delta_view` and the item queries |
| Import header (#514) | `x3d/import.hpp`, `importFile`, `importGltf` | `x3d_doc_import_file`, `x3d_doc_import_gltf` |
| glTF export | `writeGlb` | `x3d_session_write_glb` |
| Profile and version fit | `fittingProfile`, `profileShortfalls`, `requiredVersion` | `x3d_doc_fitting_profile`, `x3d_doc_profile_shortfalls`, `x3d_doc_required_version` |
| H-Anim name tables, mass and IK | `standardJointNames`, `humanoidMassProperties`, `solveJointChainIK` | `x3d_hanim_name_get`, `x3d_session_hanim_mass`, `x3d_session_hanim_ik` |
| Tick phase timings | `RuntimeSession::tick` with `TickTimings` | `x3d_session_tick_timed` |
| Camera fit | `sceneWorldBounds`, `fitCamera`, `fitClipPlanes` | `x3d_session_bounds`, `x3d_fit_camera`, `x3d_fit_clip_planes` |
| [External geometry](#external-geometry) | `ext::install`, `MeshBuildOptions::externalGeometryResolverWithContext`, `PackedMesh` | `x3d_load_options.extensions`, `x3d_session_options.external_geometry`; `x3d_session_item_mesh` unpacks packed placements |

See also [C++ SDK features without a C entry point](#c-sdk-features-without-a-c-entry-point).

## Functions

### Documents and diagnostics

| Function | Behavior |
|---|---|
| `x3d_doc_load_file` | Loads a file using SDK encoding detection, including gzip input. |
| `x3d_doc_load_memory` | Reads a byte range as XML, ClassicVRML, or JSON. `X3D_ENCODING_AUTO` sniffs the content. The optional base directory anchors relative includes. |
| `x3d_doc_load_memory_with_resources` | The same, with every Inline and EXTERNPROTO document fetched through an `x3d_resource_handler` instead of the local file system. |
| `x3d_doc_load_memory_with_options`, `x3d_doc_load_file_with_options` | The same loads with `x3d_load_options` (see [Load options and cancel](#load-options-and-cancel)). NULL options behave as `x3d_doc_load_memory` with `X3D_ENCODING_AUTO`, or as `x3d_doc_load_file`. |
| `x3d_cancel_create`, `x3d_cancel_request`, `x3d_cancel_reset`, `x3d_cancel_free` | A cancel flag for loads and sessions. `x3d_cancel_request` may be called from any thread. |
| `x3d_doc_validate` | Reports every [`sdk::validate`](subsystems/validation.md) diagnostic without creating a session. Categories: `RANGE`, `PROTO`, `INLINE`, `READER` (unknown node, coerced value or profile token, cyclic USE), `VERSION`, `ROUTE`, `PROFILE`, `DUPLICATE_META`, `UNUSED_PROTO`, `COORD_INDEX`, `HANIM`, `DEF_NAME`, `IMPORT` (import warnings only, see `x3d_doc_import_file`), and `SCRIPT`: an error per Script program (`sourceCode` or inline `ecmascript:` url entry) that the linked engine does not compile, "Script 'DEF': message" (none without an engine). |
| `x3d_diagnostics_count`, `x3d_diagnostics_get` | Count or read diagnostics by zero-based index. |
| `x3d_doc_write` | Serializes the document as XML, ClassicVRML, or JSON. The buffer size excludes the trailing NUL. |
| `x3d_doc_fitting_profile` | The first of Core, Interchange, CADInterchange, Interactive, Immersive, MedicalInterchange and Full whose components cover the scene (`fittingProfile`), as a static name; `X3D_ERR_NOT_FOUND` when none does. |
| `x3d_doc_required_version` | The lowest X3D version whose nodes and fields cover the authored content (`requiredVersion`), 3.0 at least. |
| `x3d_doc_profile_shortfalls`, `x3d_shortfalls_count`, `x3d_shortfalls_get`, `x3d_shortfalls_free` | The components the scene uses above a profile (NULL: the declared one) plus the document's `component` statements, for its declared version (`profileShortfalls`): component, level and up to three node types. An unknown profile name is `X3D_ERR_ARGUMENT`. |
| `x3d_doc_import_file` | Imports a glTF (`.gltf`, `.glb`) or BVH model as a document (`importFile` with the built-in backends; Assimp and USD are optional C++ backends). `x3d_import_options` sets the backend, output path (texture urls are relative to its directory, and the textures are written below it), assets and texture roots, `no_textures`, `hanim`, `autoplay`, `samples_per_interval` and `bvh_metres_per_unit`. The optional warnings list holds `X3D_DIAGNOSTIC_IMPORT` entries for content the backend could not map. `X3D_ERR_IO` when the file cannot be opened, `X3D_ERR_PARSE` when no backend reads it. |
| `x3d_doc_import_gltf` | Imports glTF bytes a host fetched, in place (`importGltf`): nothing is written, relative uris resolve against `base_url`, external buffers come through the resource handler as `X3D_RESOURCE_INLINE` (`X3D_PENDING` while pending), and images become texture urls the session resolves. |
| `x3d_doc_free`, `x3d_diagnostics_free`, `x3d_buffer_free` | Release the respective results. |

### Editing a document

These calls change an `x3d_doc` in place, as an authoring tool does; save it
with `x3d_doc_write`. A session consumes its document, so edit before
`x3d_session_create`. The edits go through
[SceneBuilder](subsystems/authoring.md#scenebuilder).

| Function | Behavior |
|---|---|
| `x3d_doc_create_node` | A detached node of a built-in type, or an instance of a PROTO or EXTERNPROTO the scene declares. Unknown type: `ERR_ARGUMENT`. |
| `x3d_doc_find_def` | The node a DEF name binds. |
| `x3d_doc_node_describe` | Type (the PROTO name for an instance), DEF name, whether it is a PROTO instance, whether it is reachable from a root. |
| `x3d_doc_set_def` | Binds a DEF name, following the ROUTEs that name the node. NULL or `""` removes it; `ERR_ARGUMENT` while a ROUTE or a second USE needs it, or when the name binds another node. |
| `x3d_doc_field_count`, `x3d_doc_field_desc` | Reflected fields, then author-declared fields (Script, shader); a PROTO instance lists its interface. |
| `x3d_doc_get_field_text`, `x3d_doc_set_field_text` | A value as XML attribute text, in both directions. Malformed text: `ERR_PARSE`, value unchanged. Node fields: `ERR_TYPE`. inputOnly and outputOnly: `ERR_NOT_READABLE` / `ERR_NOT_WRITABLE`. |
| `x3d_doc_child_count`, `x3d_doc_child` | Nodes in a slot; a NULL parent names the root nodes. |
| `x3d_doc_insert` | Puts a node at an index (`SIZE_MAX` appends) of a node field, or of the roots. An empty field takes the child's containerField. An SFNode slot must be empty; a child that contains the parent is `ERR_ARGUMENT`. A node already in the scene is shared (DEF/USE). |
| `x3d_doc_remove` | Takes the node at an index out of its slot. A node in the scene nowhere else loses its DEF binding and the ROUTEs, IMPORTs and EXPORTs that name it; the handle still names it, so it can be inserted again. |
| `x3d_doc_route_count`, `x3d_doc_route` | ROUTEs as DEF names and fields. |
| `x3d_doc_add_route` | Adds a ROUTE between two nodes in the scene: output to input, same type (`ERR_TYPE`). `set_x` and `x_changed` name inputOutput `x`. An endpoint without a DEF gets a generated `_Type<n>` name. |
| `x3d_doc_remove_route` | Deletes the ROUTE at an index. |

An `x3d_doc_node` belongs to its document and stays valid until
`x3d_doc_free`. Strings in `x3d_doc_node_info`, `x3d_route_info` and
`x3d_field_desc` stay valid until the next call on the document.

A PROTO instance is one node: its fields are the interface, its body is not
reachable through these calls, and its node-valued interface fields are
`ERR_UNSUPPORTED`. Setting an interface field rebuilds the body from the
declaration; the instance's handle and DEF name follow the new body. An
instance out of the scene drops its body's peer nodes and internal ROUTEs, and
gets a fresh body when it is inserted again. Inserting into or removing from a
node field that a Script or shader declares is `ERR_UNSUPPORTED`.

### Load options and cancel

`x3d_load_options` bounds the work one load may do. `struct_size` is the
caller's `sizeof`, and it must cover `encoding`. A zero field, or one past
`struct_size`, keeps the default limit. The work counts cover every nested
Inline and EXTERNPROTO document and every PROTO expansion.

| Field | Effect |
|---|---|
| `encoding`, `base_dir`, `resource_handler`, `resource_user` | Apply to memory loads, as in `x3d_doc_load_memory_with_resources`. A file load uses the file's own directory and the local file system. |
| `defer_extern_protos` | Memory loads may accept a pending EXTERNPROTO and attach it on a subsequent session tick. Keep the load resource callback and its user data valid until the document is freed or its session is destroyed. The default reports `X3D_PENDING` from the load. |
| `cancel` | A requested `x3d_cancel` stops the load with `X3D_ERR_CANCELLED`. |
| `timeout_seconds` | Above 0, the load stops with `X3D_ERR_CANCELLED` once that much time has passed. |
| `max_input_bytes`, `max_document_depth`, `max_nodes`, `max_proto_instances`, `max_inline_loads`, `max_field_elements` | Each count above its limit stops the load with `X3D_ERR_LIMIT`. `x3d_last_error` names the limit. |

`x3d_session_options.cancel` governs a session. It stops
`x3d_session_create`. It is checked before each tick, which then changes
nothing, so queued events stay queued. It also stops snapshot and delta
walks. Each of these returns `X3D_ERR_CANCELLED`. A cancel requested from
another thread while a tick starts also leaves that tick without effect. After
a cancelled snapshot or delta, no item is live. Both delta functions return
`X3D_ERR_CANCELLED` until a snapshot succeeds, indexed or unindexed.
`x3d_cancel_reset` lets the governed operations run again.
A typical host requests the cancel from a watchdog
thread when a frame budget passes.

Validation success means the diagnostics are available. Inspect their severity
to determine whether the document has errors.

| Severity | Diagnostics |
|---|---|
| Warning | Range, PROTO and EXTERNPROTO expansion, Inline expansion, and reader recovery |
| Error | Content newer than the declared X3D version, rejected ROUTEs, and unresolved ordinary DEF endpoints in scene ROUTEs |

An unresolved IMPORT endpoint can bind when its Inline loads. Validation
covers the checks in the table. File loading and session Inline resolution use
the same local-file boundary. Relative URLs resolve from the file that declares
them. The top-level file's directory, or the memory loader's base directory,
bounds the entire include tree. The memory loader uses the working directory
at load time when `base_dir` is NULL or empty, and an empty base when the host
has no working directory (WebAssembly without a filesystem). A `base_dir` that
contains `://` is kept as written: it is a URL, and the base reported with
textures and Anchor activations, not a local directory.

### Resource handler

`x3d_resource_handler(user, url, kind, &data, &size)` supplies bytes for a
URL the runtime needs. `url` is fragment-free and resolved against the
requesting document's base, which may be a URL. `kind` is
`X3D_RESOURCE_INLINE`, `_EXTERNPROTO`, `_TEXTURE`, `_MOVIE`, `_AUDIO`,
`_SHADER`, `_FONT`, `_EXTERNAL_GEOMETRY`, `_SCRIPT`, or `_METADATA`.
A LoadSensor watching a GeoMetadata node uses `X3D_RESOURCE_METADATA`.

| Return | Effect |
|---|---|
| `X3D_RESOURCE_READY` | The adapter copies `size` bytes from `data` before the call returns. |
| `X3D_RESOURCE_FAILED` | The next url candidate is tried. |
| `X3D_RESOURCE_PENDING` | An Inline stays unloaded, with no diagnostic, and the session asks again on each later tick until the handler answers READY or FAILED. An EXTERNPROTO needed by an Inline makes that Inline pending. A Script url stays unloaded and is asked for again on later ticks. An EXTERNPROTO in the loaded document makes `x3d_doc_load_memory_with_resources` return `X3D_PENDING` with no document; `x3d_last_error` lists the pending urls. |

An Inline url ending in `.gltf` or `.glb` (or a `data:model/gltf…` url) is
imported as a glTF model: its external buffers come through the handler as
`X3D_RESOURCE_INLINE`, and its images become texture urls (embedded images as
`data:` urls). See [Asset import](subsystems/asset-import.md#inline-and-inlinegeometry-urls).

A host that fetches asynchronously, such as a browser, starts the fetch on the
first PENDING answer and keeps the bytes to answer later requests. On
`X3D_PENDING` from the loader it waits for those fetches and loads again. Pass
the same handler to the document loader and the session. See
[ADR-0101](../explanation/decisions/0101-pending-inline-content.md).

### External geometry

`x3d_load_options.extensions` expands the SDK's extension EXTERNPROTOs
([ADR-0001](../explanation/decisions/0001-ext-firewall.md)): an
`urn:x3d-cpp-gen:ext:ExternalGeometry` instance becomes a native
`ExternalGeometry` node, in the document, its Inline documents, and the
Inlines its session loads later. Without a resource handler, those documents
load from the local file system under the base directory. A library built
without `X3D_CPP_BUILD_EXT` returns `X3D_ERR_UNSUPPORTED`.

The session decodes geometry it does not tessellate itself once per node and
shares the mesh among the node's placements. That covers `ExternalGeometry`
and, with or without extensions, an instance of an EXTERNPROTO the loader
could not resolve, such as a host's own binary geometry declaration.

| `external_geometry` handler | Decoding |
|---|---|
| NULL | Binary STL for `ExternalGeometry`, from `.stl` url entries in authored order, through `resource_handler` as `X3D_RESOURCE_EXTERNAL_GEOMETRY` or from local files. Needs the ext layer. |
| Set | `x3d_external_geometry_handler(user, request, &mesh)` receives the node, its type name (the PROTO name for an unresolved instance), `base_url` (the directory of the document that holds it, an Inline's own directory inside an Inline), and the MFString `url` and SFString `contentType` field or fieldValue, verbatim. Session calls from it return `X3D_ERR_BUSY`. |

| Handler answer | Effect |
|---|---|
| `X3D_RESOURCE_READY` | The adapter copies the `x3d_packed_mesh` slabs before the call returns. A layout whose views overrun their slabs, disagree on `vertex_count`, use an unsupported component count or type, or index past `vertex_count` is a malformed failure and draws nothing. |
| `X3D_RESOURCE_PENDING` | Nothing is drawn. The delta after each later tick asks again, and the answer that turns READY adds the placements. |
| `X3D_RESOURCE_FAILED` | Nothing is drawn until a field edit of the node asks again. |

`x3d_packed_mesh` follows glTF accessor layout: eight attribute slots
(`X3D_PACKED_POSITION` to `X3D_PACKED_WEIGHTS`), each a little-endian slab with
`byte_offset`, `byte_stride` (0 for tightly packed), `component_type` (the glTF
constants `X3D_COMPONENT_BYTE` to `X3D_COMPONENT_FLOAT`), `components` and
`normalized`, plus optional `X3D_COMPONENT_USHORT` or `_UINT` indices. `x3d_session_item_mesh` and `x3d_session_item_deformed_mesh` unpack a
packed placement into the usual float arrays:

| Packed slot | Mesh array |
|---|---|
| Position, normal, tangent | `positions`, `normals`, `tangents`, with normalized integers decoded |
| Texcoord 0 and 1 | `texcoords` and `texcoord_set_count`: 1 with texcoord 0, 2 with both. Texcoord 1 alone is not a set. `x3d_session_item_material` clamps texture channels to this count. |
| Colour | `colors`; `color_alpha` is 1 only for a four-component view. A three-component view gets alpha 1. |
| Indices | `indices`, the trivial run for a non-indexed slab |
| Joints, weights | Not exposed. Packed placements are not skinned. |

### 3D Tiles

`x3d_tileset_create(json, size, document_uri, &options, &tileset)` takes the
exact root JSON byte count and a nonempty URI for resolving relative paths.
Zero-initialize `x3d_tileset_options` and set `struct_size` to its size in
bytes. It must include `asset_user`. Malformed root JSON returns
`X3D_ERR_PARSE`. A root larger than `json_bytes` returns `X3D_ERR_LIMIT`.

| Option | Meaning |
|---|---|
| `asset_handler`, `asset_user` | Required resource handler for original tile, subtree, buffer and schema bytes. Requests use `X3D_RESOURCE_INLINE`. |
| `inline_handler`, `inline_user` | Optional resource handler for model urls; without it the asset handler answers them. The adapter imports glTF and GLB bytes itself and decodes embedded GLB data URIs without a request ([Asset import](subsystems/asset-import.md#inline-and-inlinegeometry-urls)). Any other model is parsed as an X3D document, whose nested references load through the same handler. |
| `origin`, `basis` | Three geocentric coordinates in metres and an optional pointer to nine doubles giving the east, up and south vectors in order. With NULL basis, placements use origin subtraction alone. |
| `json_bytes`, `content_bytes`, `resident_bytes`, `tiles`, `depth`, `children`, `instances`, `points`, `requests_per_tick`, `in_flight_requests`, `subtree_bits`, `metadata_values` | Zero and omitted trailing fields keep the [controller defaults](subsystems/3d-tiles.md#selection-and-limits). |

`x3d_tileset_tick(tileset, views, count, maximum_error_pixels, &selection)`
accepts up to 16 `x3d_tile_view` records. Set each `struct_size` to the
array stride in bytes, including at least `height_pixels`. Supply a
world-space `eye` and positive `height_pixels`. A `world_to_clip` pointer to 16
column-major floats supplies both frustum and focal scale. Set `clip_depth`
to `X3D_CLIP_GL` (zero or omitted) or `X3D_CLIP_ZERO_TO_ONE`. Without a
matrix, supply `vertical_fov` in radians between zero and π. The error threshold
must be nonnegative. All numbers must be finite. The largest visible error
governs refinement. Zero views releases resident content and permits NULL.

| Function | Result |
|---|---|
| `x3d_tile_selection_pending` | A nonzero flag means more work is outstanding. A pending request leaves the tick successful and can coexist with drawable content. Tick again to retry. |
| `x3d_tile_selection_error_count`, `x3d_tile_selection_error` | Content errors as borrowed strings, one per index. |
| `x3d_tile_selection_count`, `x3d_tile_selection_get` | Each `x3d_tile_content` gives the declaring `tileset_uri`, resolved `uri`, `group` when `has_group` is set, and `placement_count`. |
| `x3d_tile_selection_placement` | Copies the indexed placement into 16 column-major doubles mapping model coordinates to X3D world coordinates. |
| `x3d_tile_selection_document` | Copies the displayed graph, DEF bindings and scene-level ROUTEs into an independent `x3d_doc`. The copy omits PROTO declarations, Inline loader state and the controller callbacks. Pass a resource handler when creating a session that needs further resources. The host applies each placement separately. |
| `x3d_tile_selection_free`, `x3d_tileset_destroy` | Release one selection or the controller. |

For a picked render item, `x3d_session_item_metadata_count` and
`x3d_session_item_metadata_get` enumerate metadata along its path, outermost
first. Use `x3d_session_metadata_count` and `x3d_session_metadata_get` to
enumerate a MetadataSet's children. Read `name`, `reference` and leaf
`value` with `x3d_session_get_field`. Given a property table node and a
[resolved feature ID](subsystems/3d-tiles.md#metadata-and-feature-picking),
`x3d_session_feature_properties` returns the row MetadataSet. An absent row
returns `X3D_ERR_NOT_FOUND`. A table of the wrong node type returns
`X3D_ERR_TYPE`.

### Sessions, fields, and listeners

| Function | Behavior |
|---|---|
| `x3d_session_create` | Consumes the document and starts a session with standard runtime behavior. |
| `x3d_session_create_with_options` | The same, with `x3d_session_options`: `interactive` installs pointing-device sensors, Anchors, key-device sensors and SDK navigation, `anchor_handler` receives Anchor activations, and `emit_collision_proxies` emits §37 collision geometry as collision-proxy items, `resource_handler` fetches Inline documents loaded at run time, LoadSensor resources, Script urls and shader part urls, `scripts` runs Script nodes on the linked engine or on `script_host` (see [Scripts](#scripts)), and `shader_validator` checks shader programs (see [Shader programs](#shader-programs)), and `glyph_handler` supplies Text glyph metrics (see [Text glyphs](#text-glyphs)). `disable_physics` opts out of [rigid-body physics](#rigid-body-physics). `struct_size` is the caller's `sizeof`; fields past it keep their zero value. NULL options behave as `x3d_session_create`. |
| `x3d_session_tick` | Advances to a finite, nondecreasing time in seconds. Equal timestamps are allowed. |
| `x3d_session_tick_timed` | The same, filling `x3d_tick_timings` with the milliseconds spent in systems and the cascade, post-cascade hooks, transforms and bounds (`TickTimings`). `x3d_session_tick` reads no clock. |
| `x3d_session_render_audio` | Pulls interleaved samples from an audio-enabled session. See [Audio](#audio). |
| `x3d_session_set_view_volumes`, `x3d_session_set_view_volumes_with_eyes`, `x3d_session_set_view_volumes_ex` | Supply [view volumes and optional eyes](#multiple-views) before ticking. |
| `x3d_session_destroy` | Frees the session and invalidates its node handles and listener IDs. |
| `x3d_session_find_def` | Resolves a case-sensitive scene DEF name or a currently bound IMPORT alias. StaticGroup descendants return `X3D_ERR_NOT_FOUND`. |
| `x3d_session_node_path`, `x3d_session_find_path` | A node's [`NodePath`](subsystems/execution-context.md#node-identity-and-paths) as text, and the node a path text names. The text is `[inline '::']* name` for a DEF or IMPORT AS name (Inline contexts by DEF, outermost first) or `/roots/n(/field/n)*` for a position from the root nodes; names write `:` `$` `/` `%` `#` `[` `]` as `%XX`. X3DRC addresses use the same text. Malformed text is `X3D_ERR_ARGUMENT`; an unreachable node, an empty position or a StaticGroup descendant is `X3D_ERR_NOT_FOUND`. |
| `x3d_session_inline_diagnostics` | Inline load reports appended since the host's cursor (start at 0 to include parse-time reports), advancing the cursor. Deferred loads report during ticks. |
| `x3d_session_anchor_diagnostics` | Every in-scene `#Viewpoint` an Anchor activation missed, in activation order. |
| `x3d_resource_diagnostics_count`, `x3d_resource_diagnostics_get`, `x3d_resource_diagnostics_free` | Read a report list: `reason` (`X3D_RESOURCE_REASON_UNRESOLVED`, `_PENDING`, `_MALFORMED`, `_UNSUPPORTED`, `_CYCLE`, `_SOURCE`, `_CAPABILITY_MISMATCH`, `_INTERFACE_MISMATCH`), `source_url`, `url`, `node_type`, `node_def`, `field` and `detail`, borrowed until the list is freed ([ADR-0079](../explanation/decisions/0079-resource-requests-and-typed-diagnostics.md)). |
| `x3d_session_get_field` | Copies a readable field by its exact reflected X3D name. |
| `x3d_field_value_view`, `x3d_field_value_free` | Borrow the typed data from a read result, or release the result. |
| `x3d_session_set_field` | Queues a value for an `inputOutput` field. |
| `x3d_session_post_event` | Queues a value for an `inputOnly` or `inputOutput` field. |
| `x3d_session_add_field_listener` | Registers a callback for observed writes to a readable `inputOutput` or `outputOnly` field. Returns a session-local ID. |
| `x3d_session_remove_field_listener` | Removes the registration identified by the ID. |

### Multiple views

`x3d_session_set_view_volumes(session, matrices16, count)` takes up to 16
consecutive column-major world-to-clip matrices of 16 floats each. Clip
coordinates use `-w <= x,y,z <= w`. The call copies the data and replaces the
stored volumes. A VisibilitySensor is visible when its world-space box may
intersect any supplied frustum. Matrices containing NaN or infinity are
ignored. A zero count clears the list and permits `NULL`. If the list has no
usable matrices, the sensor uses its layer's bound-viewpoint frustum. A count
above 16 or a positive count with `NULL` returns `X3D_ERR_ARGUMENT` and keeps
the previous volumes.

The runtime derives a position and up direction from each usable perspective
matrix. For a parallel projection or an explicit eye, use
`x3d_session_set_view_volumes_with_eyes(session, matrices16, eyes, count)`.
Each copied `x3d_view_eye` has world-space `position[3]` and `up[3]` arrays.
A missing array with positive count, a non-finite eye component or a zero up
vector returns `X3D_ERR_ARGUMENT` and preserves the previous list.

`x3d_session_set_view_volumes_ex(session, matrices16, eyes, pixels2, count, depth)`
accepts optional eyes and an optional array of `count` positive width-height
pairs (`int32_t`) for indexed layout and picking. Both arrays are copied.
Choose `X3D_CLIP_GL` or `X3D_CLIP_ZERO_TO_ONE` for signed or unsigned clip Z.
Reversed depth and infinite far work with either convention. Invalid sizes
or depth return `X3D_ERR_ARGUMENT` without changing the list.

Set the volumes before drawing multiple views. Requesting a second indexed
view with an empty list warns once per session on stderr because VisibilitySensor
falls back to the symmetric Viewpoint frustum. The runtime cannot detect a host
drawing one unindexed feed several times. Pivot pans and scene framing use the
[combined view extents](subsystems/system-navigation.md#gestures-viewall-and-reset).

Pass a zero-based index to `x3d_session_snapshot_view(session, i, &delta)`,
`x3d_session_delta_view(session, i, &delta)` or
`x3d_session_pick_view(session, i, ray, hits, capacity, &count)`.
An ignored matrix leaves a gap at its original index. A missing index or
unavailable eye returns `X3D_ERR_ARGUMENT` and leaves the feed intact.
Each indexed draw and pick uses that eye for LOD and Billboard on the
navigation layer. The host projects the draw with its matrix. Unindexed
draws, picks and LOD events use the tracked viewer. VisibilitySensor
tests the union of frusta. See
[multiple views](subsystems/system-viewdependent.md#multiple-views).

`x3d_session_pick_pixel(session, i, x, y, hits, capacity, &count)` uses
finite pixel coordinates measured from the lower left of view `i`. Its centre
is `(width / 2, height / 2)`. Without a per-view size the session surface
supplies the dimensions. Hit distance starts at the host near plane and
hits beyond a finite far plane are excluded. If an explicit eye has no
usable inverse projection, the bound camera supplies the ray. The call
uses the [usual hit buffer](#selecting-placements) and leaves pointer state
unchanged. An explicit world ray remains unbounded.

There is one live feed. Read items before extracting the next view. A
change of view in a delta, including a return to the unindexed viewer,
removes the previous live set and adds the new one. An indexed pick leaves
the feed intact. Its item IDs refer to the last extraction.

### Placement visibility

`x3d_session_visible_items(session, matrices16, views, flags, width, height,
masks, capacity, count)` reads the last extraction. Pass 1 to 16 consecutive
column-major world-to-clip matrices. Flags zero selects depth 0 through w
for forward and reverse Z. `X3D_VISIBILITY_GL_DEPTH` selects −w through w
for matrices supplied to `x3d_session_set_view_volumes`. The calls are independent.
Pass viewport dimensions in pixels, or zero for unknown dimensions.

The required count includes dormant slots and can exceed the live count from
`x3d_session_item_count`. Pass null and zero capacity to
measure it. Short capacity returns `X3D_OK` with the required count and
leaves the buffer untouched. Otherwise bit i of `uint16_t masks[id]` is set
when view i may see that placement. Dormant slots are zero. Invalid pointers,
flags or view counts return `X3D_ERR_ARGUMENT`.

`x3d_reverse_projection` takes a camera and positive aspect. Perspective uses
an infinite far plane when `far_limited` is zero. Orthographic projection
preserves the extent centre and requires `far_plane > near_plane`.

`x3d_session_bounds` returns the union of the last extraction's world
placement boxes (`sceneWorldBounds`). `x3d_fit_camera` builds a perspective
camera that frames an `x3d_bounds` from a direction (`fitCamera`), for hosts
with no bound Viewpoint; `x3d_fit_clip_planes` sets a camera's near and far
planes around a box (`fitClipPlanes`). Bounds that are not finite or have
`min` above `max` are `X3D_ERR_ARGUMENT`.

`x3d_off_axis_projection` takes four world-space triples
(eye, lower left, lower right, upper left), near and far distances,
`far_limited` and `reverse_z`. It writes separate projection and view
matrices for a rectangular wall facing the eye. Both helpers use depth 0
through w. See [ADR-0123](../explanation/decisions/0123-placement-visibility.md).

### Fields

Field functions accept generated and author-declared reflected names. For an
expanded PROTO instance, field lookup uses the expanded primary node; a name
the primary node lacks that is an IS-connected interface field of the instance
is described with its declared name and access, read from its first body
field, written to every body field, and reported to listeners under the
interface name. Use
`translation` for a Transform's `inputOutput` field, and `set_fraction`
for a PositionInterpolator's actual `inputOnly` field. Input calls copy
their data before returning. Delivery goes through the SDK cascade on the
next tick. A successful call confirms queueing. An input filter can reject
delivery, or a binding can detach before delivery.

Each listener receives the value the write delivered. A callback may read
fields, enqueue inputs for the following tick, and add or remove listeners. For each write, callbacks run in
registration order. Removing a listener takes effect immediately, and a
listener added during a callback starts with subsequent writes. A detached
binding stops sending notifications. Its registration can still be removed
by ID.

### Node and field introspection

| Function | Behavior |
|---|---|
| `x3d_session_node_type` | The node's X3D type name. |
| `x3d_session_field_count`, `x3d_session_field_desc` | The node's fields by index: reflected fields, then author-declared Script fields and PROTO interface fields with no IS connection. IS-connected interface fields are not listed; `x3d_session_find_field` finds them by name. |
| `x3d_session_find_field` | The description of one field by name. |

`x3d_field_desc` gives the `name`, the `type` tag and the `access`
(`X3D_ACCESS_INITIALIZE_ONLY`, `_INPUT_ONLY`, `_OUTPUT_ONLY`,
`_INPUT_OUTPUT`). SFNode, MFNode, SFImage and MFImage fields report
`X3D_SFNODE`, `X3D_MFNODE`, `X3D_SFIMAGE` and `X3D_MFIMAGE`; their values stay
unavailable through the field API. A type
the C API cannot carry reports 0. A field description's `name` lasts until the
next `x3d_session_field_desc` or `x3d_session_find_field` call; the
`x3d_session_node_type` string lasts until the next call of that function.

### Interaction

Pointer, key and navigation input (`x3d_session_set_pointer`, the key calls,
the navigation gestures, `x3d_session_set_nav_key` and
`x3d_session_set_nav_mode`) need a session created with `interactive` set.
Without it they return `X3D_ERR_UNSUPPORTED`. The queries and viewpoint calls
work on any session: without `interactive`, `x3d_session_navigation` reports
`X3D_NAV_NONE` and `x3d_session_pointer_target` reports no hit. Input calls
apply on the next tick.

| Function | Behavior |
|---|---|
| `x3d_session_set_pointer` | The pointer for the next tick: normalized screen position (x right, y up), the world ray through it, `present`, the primary `button` and the held `modifiers` (`X3D_MODIFIER_SHIFT`, `_CTRL`, `_ALT`). Pointing sensors pick with the ray; navigation drags with the screen position. Each change of `button` is queued with that call's position and each tick takes one change, so call it for every press and release as it happens. A non-finite position or ray component returns `X3D_ERR_ARGUMENT`. |
| `x3d_session_pointer_target` | What a press would hit now: the hit point, whether a pointing-device sensor or an Anchor would activate, and the Anchor's description. It changes no pointer, hover or grab state. |
| `x3d_session_pick_pixel` | [Pick through a registered view](#multiple-views) without setting the pointer. |
| `x3d_session_pick`, `x3d_session_pick_view` | [Select placements](#selecting-placements) under the pointer or along a world ray. An [indexed pick](#multiple-views) tests the navigation layer. Both work without installed sensors and leave pointer, hover and grab state unchanged. |
| `x3d_session_set_nav_key` | Holds or releases a navigation key (`X3D_NAV_KEY_FORWARD`, `_BACK`, `_LEFT`, `_RIGHT`). |
| `x3d_session_key_character`, `x3d_session_action_key`, `x3d_session_modifier_key` | KeySensor and StringSensor input: one well-formed UTF-8 character, a §21 Table 21.2 action key code (1–20), or a modifier (1 shift, 2 control, 3 alt). Other values return `X3D_ERR_ARGUMENT`. |
| `x3d_session_string_key` | StringSensor editing (§21.4.2): `X3D_STRING_KEY_TERMINATE` ends the string (`finalText`), `X3D_STRING_KEY_DELETE` removes the preceding character. |
| `x3d_session_nav_zoom`, `x3d_session_nav_pan`, `x3d_session_nav_move` | Navigation gestures. See [Navigation](subsystems/system-navigation.md#exposed-interface). |
| `x3d_session_nav_view_all`, `x3d_session_nav_reset` | Frame the whole scene (§23.4.6), or return to the bound viewpoint. |
| `x3d_session_view_offset`, `x3d_session_set_view_offset` | Read the user's navigation offset from the bound viewpoint as of the last tick (column-major 4×4 in the viewpoint's frame; identity before the first tick), or replace it on the next tick. A host keeps the view across a reload of the same world by reading it and the bound viewpoint first, then binding that viewpoint and setting the offset. A non-finite element is `X3D_ERR_ARGUMENT`. |
| `x3d_session_set_nav_mode` | Overrides `NavigationInfo.type`; `X3D_NAV_SCENE` restores it. |
| `x3d_session_navigation` | The mode the last tick used, the modes the bound NavigationInfo offers (bit `1 << mode`), `speed`, `avatar_size`, `visibility_limit`, the bound viewpoint's `near_distance` and `far_distance` (-1 when not authored) and its index in the viewpoint list. |
| `x3d_session_viewpoint_count`, `x3d_session_viewpoint` | The viewpoints of every layer in document order (`ctx.sceneViewpoints()`, see [extraction](subsystems/extract.md)): node, description, type name and whether it is bound in the active layer. Every viewpoint call reads the current scene, so an index always names the same viewpoint in all of them. |
| `x3d_session_viewpoint_group_count`, `x3d_session_viewpoint_group` | The ViewpointGroups enclosing a viewpoint, outermost first (§23.4.7): node, description, `displayed`, `in_range` (size 0 0 0, or the last tick's viewer inside `center` ± `size`/2) and `retain_user_offsets`. A viewpoint is usable when every group is in range, and belongs in the list when it is usable and every group is displayed. |
| `x3d_session_bind_viewpoint` | Queues `set_bind` TRUE on a viewpoint by index. `X3D_ERR_ARGUMENT` when an enclosing ViewpointGroup is out of range. |

An Anchor whose url is a fragment binds that viewpoint in the runtime. Any
other url reaches `anchor_handler` during the tick with the authored urls,
parameters, base url and description. The views last for the callback. The
host loads the url after the tick returns.

The optional `anchor_candidate_handler` takes precedence over
`anchor_handler` and receives external URLs one at a time in authored order.
For a candidate X3D document, use `x3d_session_check_anchor_world` to compare
its profile and component requirements with the current session before accepting
it. Local viewpoint fragments can still bind in the runtime.

### Selecting placements

`x3d_session_pick(session, ray, hits, capacity, &count)` reports the nearest
surface of each hit placement, ordered by world distance from the ray origin.
Ties follow scene traversal order. A NULL `ray` uses the current pointer and
returns zero hits when it is absent. An explicit `x3d_ray` works on any
session. Its world-space origin and direction must be finite and the direction
must be nonzero.

```c
x3d_pick_hit nearest;
size_t count;
if (x3d_session_pick(session, NULL, &nearest, 1, &count) == X3D_OK && count) {
    /* nearest.shape identifies the node, nearest.item_id its placement. */
}
```

The function writes up to `capacity` entries and reports the total in
`count`. Pass NULL for `hits` and zero capacity to size a buffer. Exceeding
the graph walk budget returns `X3D_ERR_LIMIT`.

| `x3d_pick_hit` member | Meaning |
|---|---|
| `item_id` | Placement ID in the last snapshot or delta, or `UINT32_MAX` if the path has no live item. Extract the current frame first to match the displayed placements. Picking never consumes a delta. |
| `distance`, `point`, `normal` | Distance, surface point and unit normal in world space. |
| `triangle_index`, `barycentric` | Zero-based triangle in the pick mesh and three weights in vertex order. Analytic, splat and bounds hits have `UINT32_MAX` and three zero weights. |
| `shape`, `geometry` | The last node on the path and its geometry. Splats and volumes serve as both. A live particle surface has NULL geometry. StaticGroup descendants have NULL handles. |
| `path`, `path_count` | Array of `x3d_pick_step` entries from the outermost root through the Shape, including every enclosing group. |

Each step gives the session `node` handle, its local `def` (empty if unnamed)
and its slot. An empty `field` means `index` selects a scene root. Otherwise
the slot is the parent's node field and zero-based index, with zero for
SFNode. Two Transforms sharing a Shape give different paths and item IDs
but the same Shape handle.

On a step with `enters_inline`, `node` is the Inline and the next step
indexes its mounted scene's roots. A nonempty `proto_name` marks the
expanded primary node of that PROTO instance. Use the returned handles
directly with `x3d_session_node_type` and field calls. Local DEF names stay
in their own scopes. An editor can follow `field` and `index` with
`x3d_doc_child` in a matching document up to the Inline or PROTO instance.
The document API treats a PROTO instance as one node.

Paths and their strings last until the next pick (indexed or unindexed), tick or
session destruction. Node handles remain allocated until session destruction
and report `X3D_ERR_DETACHED` after detachment.

### Render feed

ABI 6 exposes `x3d_camera_data.far_limited` for `x3d_session_camera`,
each `x3d_layer_data.camera` and each `x3d_rendered_texture_data.camera`.
Use the camera's own `near_plane` and check `far_limited` before using
`far_plane` as a clipping distance. A value of 1 means a positive
Viewpoint `farDistance` or, in its absence, a positive NavigationInfo
`visibilityLimit`. Zero means unlimited even though `far_plane` contains a
finite hint. The [reference cameras](../explanation/decisions/0119-reverse-z.md)
use an infinite perspective projection in this case.

| Function | Behavior |
|---|---|
| `x3d_session_snapshot` | Starts a fresh baseline and returns all live placement IDs in `added`. |
| `x3d_session_snapshot_view`, `x3d_session_delta_view` | Snapshot or delta for a [specified view](#multiple-views). |
| `x3d_session_delta` | Returns changes from the latest tick. The first call returns a baseline. Repeating the call with no changes returns an empty delta. Switching back from an indexed view replaces the live set. |
| `x3d_delta_view`, `x3d_delta_free` | Borrow the arrays and flags, or release the delta. |
| `x3d_session_write_glb` | Binary glTF 2.0 of the last extraction's live placements with their lights, cameras, background, fog and TimeSensor-driven animations (`writeGlb`). `x3d_glb_options` (NULL keeps the defaults) carries an `image_handler` asked for each texture url resolved against its base with `X3D_RESOURCE_TEXTURE` (PNG and JPEG are embedded, anything else stays a url reference), `cancel` and `timeout_seconds` (`X3D_ERR_CANCELLED`), `max_bytes` (`X3D_ERR_LIMIT`) and `generator`. |
| `x3d_delta_truncated` | 1 when the walk behind the delta stopped at the graph-walk or mesh-vertex budget, so the delta is a partial view ([ADR-0099](../explanation/decisions/0099-parse-budgets-and-cancellation.md)); 0 otherwise. The delta still applies. |
| `x3d_session_item_count` | Counts live placements in the last extraction. Before extraction, the count is zero. |
| `x3d_session_item_transform` | Copies a placement's column-major world matrix to 16 caller-supplied floats. |
| `x3d_session_item_mesh` | Acquires the placement's immutable local-space mesh, unpacking [external geometry](#external-geometry). |
| `x3d_session_item_mesh_key` | The placement's mesh identity `(source, version)`. Placements with equal keys carry the same mesh, so a host uploads one buffer for every USE. |
| `x3d_session_item_deformed_mesh` | Acquires the placement's mesh after HAnim skin deformation; the base mesh for an unskinned placement. |
| `x3d_session_item_skin` | GPU skinning input fixed by a skin placement's mesh and binding: each vertex's binding source (`X3D_SKIN_KEEP` keeps the mesh value), the corner normals to skin, bind positions and the CSR (joint, weight) influences. `X3D_ERR_ARGUMENT` for a placement without a skin. The header states the formula that reproduces `x3d_session_item_deformed_mesh`. |
| `x3d_skin_view`, `x3d_skin_free` | Borrow the skin arrays, or release them. |
| `x3d_session_item_skin_pose` | The current pose, evaluated at the call: the palette, its inverse transpose for normals, humanoid and joint displacer offsets per source (NULL without displacers) and the deformed source positions for bounds and shadow fits. |
| `x3d_skin_pose_view`, `x3d_skin_pose_free` | Borrow the pose arrays, or release them. |
| `x3d_session_item_render_target` | Returns 0 for a main-scene placement, or the target key of the RenderedTexture whose scene holds it. |
| `x3d_mesh_view`, `x3d_mesh_free` | Borrow mesh arrays and topology, or release the mesh. |
| `x3d_mesh_texcoord_set` | Borrows texture coordinate set *n* (2 floats per vertex). |
| `x3d_mesh_texcoords3` | Borrows the authored TextureCoordinate3D/4D (s, t, r), 3 floats per vertex (a 4D coordinate divided by q); `X3D_ERR_NOT_FOUND` without one. |
| `x3d_session_item_material` | Copies the placement's material, its textures and its back material. |
| `x3d_material_view`, `x3d_material_texture`, `x3d_material_texture_stage`, `x3d_material_back`, `x3d_material_acoustic`, `x3d_material_free` | Borrow material parameters, a texture, a texture's stage, the back material, or the AcousticProperties, or release the copy. |
| `x3d_session_item_shader` | Copies the placement's §31 shader program, or `X3D_ERR_NOT_FOUND` when it draws with its material. |
| `x3d_shader_view`, `x3d_shader_stage_get`, `x3d_shader_field`, `x3d_shader_field_texture`, `x3d_shader_field_texture_stage`, `x3d_shader_free` | Borrow the program's language and counts, a stage's type and source, an author field's uniform value, a node field's texture or its stage, or release the copy. |
| `x3d_session_camera` | Copies the navigation layer's camera: view matrix, field of view, clip planes, and OrthoViewpoint extents. |
| `x3d_session_lights`, `x3d_lights_count`, `x3d_lights_get`, `x3d_lights_free` | Copy the extracted lights in world space, read one, or release the copy. `world_to_falloff` maps a world offset from a point or spot light into the frame its attenuation, radius and cone are measured in (column-major, no translation; identity for directional lights). |
| `x3d_session_item_lights` | Writes the indices of the lights that reach a placement into a caller buffer and reports the total. |
| `x3d_session_environment`, `x3d_environment_view`, `x3d_environment_face`, `x3d_environment_free` | Copy the bound Background (colours, angles, transparency, orientation and panorama faces), Fog, and NavigationInfo headlight, or release the copy. |
| `x3d_session_item_info` | A placement's kind (mesh, particles, volume, splats), role (visual or collision proxy), layer ordinal, viewport, `castShadow`, far-cull hint, LocalFog index, and up to six world clip planes. |
| `x3d_session_item_clip` | A placement's LayoutLayer clip rectangle (§36.4.3) as left, right, bottom, top surface fractions (`0 1 0 1` outside a LayoutLayer with a Layout). |
| `x3d_session_local_fog_count`, `x3d_session_local_fog` | The enabled LocalFogs that `x3d_item_info.local_fog` indexes: colour, type and world visibility range. |
| `x3d_session_layer_count`, `x3d_session_layer`, `x3d_session_layer_environment` | The layers to draw in LayerSet order: ordinal, viewport, pickable, active, headlight and camera, and each layer's own Background, Fog and headlight. |
| `x3d_session_set_surface` | The drawing surface in pixels and the pixels in one point, which §36 Layout PIXEL units, ScreenGroup and ScreenFontStyle are measured against (default 800 x 600, 96/72). The next tick re-publishes the placements it moves. Sizes of 0 or above 65536 and negative or non-finite densities return `X3D_ERR_ARGUMENT`. |
| `x3d_session_projectors`, `x3d_projectors_count`, `x3d_projectors_get`, `x3d_projectors_texture`, `x3d_projectors_for_item`, `x3d_projectors_free` | TextureProjector and TextureProjectorParallel in world space with their view and projection matrices and texture, and the ones that reach a placement. |
| `x3d_session_environment_lights`, `x3d_environment_lights_count`, `x3d_environment_lights_get`, `x3d_environment_lights_texture`, `x3d_environment_lights_for_item`, `x3d_environment_lights_free` | EnvironmentLights: colour, intensities, 27 diffuse coefficients, origin, environment-to-world rotation, layer ordinal, render target, diffuse and specular textures, and the lights that reach a placement. |
| `x3d_environment_lights_texture_stage` | Read a ComposedCubeMapTexture face as `x3d_texture_data` from the light snapshot. As in `x3d_environment_lights_texture`, `which` selects diffuseTexture (0) or specularTexture (1). Stages 0–5 are front, back, left, right, top and bottom. |
| `x3d_session_rendered_texture_count`, `x3d_session_rendered_texture`, `x3d_session_rendered_texture_environment` | RenderedTextures: target key, size, colour depth, depth map, whether to draw this frame, camera, output urls and frame number, and the texture scene's Background, Fog and headlight. |
| `x3d_session_generated_cube_maps`, `x3d_generated_cube_maps_count`, `x3d_generated_cube_maps_get`, `x3d_generated_cube_maps_users`, `x3d_generated_cube_maps_free` | GeneratedCubeMapTextures: target key, face size, `update`, whether to draw this frame, the world origin to draw from and the placements to leave out. Draw the six faces along the world axes ([ADR-0108](../explanation/decisions/0108-world-fixed-cube-maps.md)). |
| `x3d_session_bbox_display_count`, `x3d_session_bbox_display` | §10.3.1 `bboxDisplay` data for selected placements, including hidden content. Each entry carries the node, local box centre and size, local-to-world matrix, authored-size flag, layer and render target. Transform the eight corners and take their world-space minima and maxima to draw a world-aligned outline. |
| `x3d_session_pdu_visual_count`, `x3d_session_pdu_visual` | §28.4.4-6 radio PDU placements whose `whichGeometry` is not −1: node, world matrix, `whichGeometry` and bounding box. |
| `x3d_session_item_particles`, `x3d_particles_view`, `x3d_particles_free` | A particle placement's live particles: position, velocity, size, age, lifetime, and ramp colour and texture coordinates. |
| `x3d_session_item_particle_mesh` | The particles expanded to a mesh, with sprites facing the given camera axes. |
| `x3d_session_item_volume`, `x3d_volume_view`, `x3d_volume_texture`, `x3d_volume_style`, `x3d_volume_free` | A volume placement's data node, textures and render styles; nested Composed and Blended styles follow in the same table. |
| `x3d_session_item_splats`, `x3d_splats_view`, `x3d_splats_free` | A GaussianSplats placement's scales, rotations, opacities and spherical-harmonic coefficients, parallel to the mesh positions. `x3d_splat_data.linear_color` distinguishes linear RGB from sRGB. |

Read a delta after each tick. Apply removals first because an ID can occur in
both `removed` and `added`. IDs may have gaps and can be reused on rebuild.
Use the live IDs from the snapshot and deltas for item lookup.

| Mesh array | Contents |
|---|---|
| `positions`, `normals` | 3 floats per vertex. `normals` is NULL when the geometry has none. |
| `indices`, `topology`, `ccw`, `solid` | Triangle, line or point indices and the face rules. |
| `texcoords`, `texcoord_set_count` | Set 0, 2 floats per vertex, or NULL. A texture's `texcoord_set` names the set it samples: below `texcoord_set_count`, with a MultiTexture stage past the last set using the last one, or 0 when the mesh has none. |
| `colors`, `color_alpha` | RGBA per vertex, or NULL. Per-vertex colour replaces the material's diffuse or base colour. Its alpha replaces `1 - transparency` only when `color_alpha` is 1 (a ColorRGBA node, particles, splats); a Color node's fourth float is a filler 1. |
| `tangents` | X3D 4.1 `Tangent`: xyz and the bitangent sign per vertex, or NULL. |
| `glyph_mesh` | 1 for Text glyph quads. With a `glyph_handler` (see [Text glyphs](#text-glyphs)) their texture coordinates locate glyphs in the host atlas `x3d_mesh_glyph_atlas` names; without one they follow the SDK's monospace metrics (0.6 em advance) and carry zero texture coordinates. |
| `vertex_attribute_count` | §31.4.2 FloatVertexAttribute, Matrix3VertexAttribute and Matrix4VertexAttribute streams. `x3d_mesh_vertex_attribute` gives each one's `name`, `components` (1–4, 9 or 16) and vertex-major `values`. |
| `fog_depths` | §24.4.3 FogCoordinate: one depth per vertex in [0, 1] that replaces the viewer-distance fog depth, or NULL. |

| Texture source | What the descriptor carries |
|---|---|
| `X3D_TEXTURE_URL`, `X3D_TEXTURE_MOVIE` | `urls` resolved against `base_url`. `rgba` is set only when a texture resolver decoded the image; the adapter installs none. |
| `X3D_TEXTURE_PIXELS` | PixelTexture pixels as RGBA8 rows from the bottom. |
| `X3D_TEXTURE_MULTI` | A MultiTexture outside a material (a Background face, a projector): one stage per MultiTexture stage. A material's MultiTexture arrives as one texture per stage, each with its own source and `texcoord_set`. Each stage carries its `multi_mode`, `multi_source` and `multi_function` and the MultiTexture's `multi_color` and `multi_alpha`; a texture that is not a MultiTexture stage has `""` strings, white and 1. |
| `X3D_TEXTURE_CUBE` | ComposedCubeMapTexture faces as stages 0–5 and ImageCubeMapTexture as `urls`. For a material, sample along the world axes with the generator's direction, else `x3d_mesh_texcoords3`, else the world reflection vector, then `texture3d_matrix` ([ADR-0108](../explanation/decisions/0108-world-fixed-cube-maps.md)). For an EnvironmentLight, transform world directions by the inverse of `environment_to_world`. |
| `X3D_TEXTURE_GENERATED_CUBE`, `X3D_TEXTURE_RENDERED` | The face or image size and a `target` key. The host draws the image (`x3d_session_generated_cube_maps`, `x3d_session_rendered_texture`); a generated cube is sampled as `X3D_TEXTURE_CUBE`. Placements inside a RenderedTexture's scene report that key from `x3d_session_item_render_target`. |
| `X3D_TEXTURE_3D` | PixelTexture3D voxels as RGBA8 with `depth` slices, ComposedTexture3D slices as stages (plus the composed volume in `rgba` once every slice is decoded, the only form a volume texture offers), or ImageTexture3D `urls`. |

Use `x3d_mesh_texcoord_set3` to read the authored 3D coordinates for the
selected stream. If that stream has no authored 3D coordinates,
`x3d_material_volume_box_default` distinguishes the geometry-box default
from `(s, t, 0)` on the selected 2D stream. Apply `texture3d_matrix` to
the resulting coordinates.

Draw each entry of the layer list with the items whose `x3d_item_info.layer`
equals its ordinal, inside the item's `viewport`, clearing depth between
layers. Items whose `x3d_session_item_render_target` is non-zero belong to a
RenderedTexture and are drawn only into it. Collision proxies appear only when
the session was created with `emit_collision_proxies`.

An EnvironmentLight's `x3d_environment_light_data.layer` matches
`x3d_layer_data.ordinal` and is 0 outside a LayerSet. Its `target` is 0 for
the main scene or matches `x3d_rendered_texture_data.target` for the
RenderedTexture whose scene holds the light. These fields identify the pass
for a generated cube map used by the light.

For a light's composed cube, `stage_count` is six even when a face is
absent. An absent face has no URLs or pixels. A stage outside `stage_count`
returns `X3D_ERR_NOT_FOUND`. Face views remain valid until
`x3d_environment_lights_free`.

`x3d_texture_data` also carries the sampler (boundary modes, border colour,
filters, mipmaps, anisotropy, and the border width, priority and compression
hints), a TextureCoordinateGenerator mode with its parameters,
`generated_transform` (a row-major 3×3 matrix on `(s, t, 1)` for generated
coordinates and point-sprite footprint coordinates), the 3D
texture transform, `components` (the source image's channel count, which
§41 volume normals and transfer functions depend on), and `refresh_generation`, the source node's
[autoRefresh](subsystems/system-asset-io.md#autorefresh) count. `x3d_material_data` carries LineProperties,
PointProperties and FillProperties, and `back_material_constraint_met` (the
back material has the front's model and texture slots, §12.2.3).
`point_sprite` is 1 for a PointSet with both PointProperties and
`Appearance.texture`, and 0 otherwise.
`alpha_mode` is `X3D_ALPHA_OPAQUE`, `X3D_ALPHA_MASK`, `X3D_ALPHA_BLEND` or
`X3D_ALPHA_AUTO`, the X3D default, under which the host chooses: blend when
`transparency` is above 0 and draw opaque otherwise is the X3D 3 behaviour;
`x3d_material_acoustic` returns the AcousticProperties coefficients, or
`X3D_ERR_NOT_FOUND` without one.

### Shader programs

A placement with a supported, valid entry in `Appearance.shaders` (§31.2.2.3)
has a shader program; draw it with that program instead of the material.
`x3d_shader_data` gives the `language` ("GLSL") and the stage and field
counts. Each `x3d_shader_stage_data` has the part type
(`X3D_SHADER_VERTEX`, `_FRAGMENT`, `_GEOMETRY`, `_TESS_CONTROL`,
`_TESS_EVALUATION`), its resolved `source` and `entry_point`. Each
`x3d_shader_field_data` has the author field's `name`, authored `type`,
`access` and `value` in its GLSL uniform form (Annex I Table I.3):

| Authored type | `value.type` |
|---|---|
| SFFloat, SFDouble, SFTime | `X3D_SFFLOAT` |
| SFInt32, SFBool, SFString, SFColor, SFColorRGBA, SFVec2f/3f/4f | The same type |
| SFVec2d/3d/4d | `X3D_SFVEC2F`/`3F`/`4F` |
| SFRotation (x, y, z, angle), SFQuaternion | `X3D_SFVEC4F` |
| SFMatrix3f/3d, SFMatrix4f/4d | `X3D_SFMATRIX3F`/`4F`, row by row |
| An MF field | The MF tag of its SF element's form |
| SFImage, MFImage | `X3D_MFINT32`: width, height, components, then one packed int per pixel |
| MFString, SFNode, MFNode, or an SF field without a value yet | 0, with `count` 0 |

A node field's X3DTextureNodes, other nodes skipped, are read with
`x3d_shader_field_texture` and bind to `sampler2D`, `sampler3D`
(`X3D_TEXTURE_3D`) or `samplerCube` (`X3D_TEXTURE_CUBE`,
`X3D_TEXTURE_GENERATED_CUBE`) (Annex I Table I.2). The program's per-vertex
inputs are the mesh's vertex attribute streams, bound by name. Read the program
again when a uniform update or a linked program change lists the placement in
`updated_material`.

Part urls other than `data:` load through `resource_handler` as
`X3D_RESOURCE_SHADER`, resolved against the world's base, else from the
document's directory on the local file system. Set `shader_stage_compiler` to
compile a borrowed GLSL stage when its source arrives, including after a URL
edit. A URL edit keeps the current program active. A TRUE `activate` event
requests a link and replaces the program on success. The stage compilation
result also drives GLSL LoadSensor activity independently of program linking.

`shader_validator` checks the assembled program at initial selection and on
explicit activation. It can read the borrowed program with the `x3d_shader_*`
calls. It returns 1 for a usable program, or 0 with an optional error. An
initial failure reports `isValid` FALSE and allows selection of a later
candidate. A failed replacement preserves the previously linked program. If no
program validator is supplied, the SDK requires one VERTEX and one FRAGMENT
part and rejects duplicate stage types. Both shader callbacks run on the
session thread. Session calls from either callback return `X3D_ERR_BUSY`.

### Text glyphs

`x3d_session_options.glyph_handler(user, request, &metrics)` gives Text the
host's fonts ([ADR-0025](../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md)).
The runtime asks for one code point of a resolved `family` (`SERIF`, `SANS`,
`TYPEWRITER` or a named family; a family probe asks for `A`), a `style` and
the FontStyle `language`. It runs on the session's thread during ticks and
extraction; session calls from it return `X3D_ERR_BUSY`.

| Return | Effect |
|---|---|
| `X3D_GLYPH_READY` | The glyph lays out with `metrics`, in em units: `advance_em`, an optional box (`has_glyph_box`, `bearing_x`, `size_x`, `size_y`, `top`), `ascent` and `descent`, and with `has_atlas_uv` the `u0`, `v0`, `u1`, `v1` rectangle of atlas `atlas`. A non-finite value, a negative ascent or size, or a positive descent counts as FAILED. |
| `X3D_GLYPH_PENDING` | The glyph has no quad yet and is asked for again on a later tick. |
| `X3D_GLYPH_FAILED` | The font lacks the glyph. |

A Text whose textured glyphs come from more than one atlas gets no quads.
`x3d_mesh_glyph_atlas` returns a glyph mesh's atlas and the revision its
texture coordinates were built against. After drawing new glyphs into an
atlas, call `x3d_session_invalidate_glyphs`: the next delta lists the Text
placements using it in `updated_geometry`, even without a tick.

The change flags have the following meanings.

| Signal | When it is set |
|---|---|
| `updated_material`, `updated_skin_pose` | The listed placements have material or skin changes. Read them again with `x3d_session_item_material`, and `x3d_session_item_skin_pose` or `x3d_session_item_deformed_mesh`. |
| `background_changed`, `lights_changed` | A snapshot initializes the state, or the extractor reports a changed background or light list. |
| `camera_changed`, `fog_changed` | A snapshot or advancing delta requests a refresh, including when the values stay the same. |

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

SFNode, MFNode, SFImage, and MFImage are unavailable through the field API.
The C adapter attaches no audio backend. Interactive input is installed only
by `x3d_session_create_with_options`. The adapter uses the SDK defaults for
texture decoding and asset resolution outside local document includes.

## Rigid-body physics

With `X3D_CPP_BUILD_PHYSICS=ON`, sessions attach Jolt by default.
`x3d_session_tick` advances rigid bodies, joints and collision sensors using
the SDK's default fixed-step clock. Set `x3d_session_options.disable_physics`
to a nonzero value to disable physics for that session. Zero, an older
`struct_size` that ends before the field, or omitted options keep the default.

`x3d_physics_backend()` returns `"jolt"` when the library includes Jolt and
NULL otherwise. `x3d_session_body_state` reads a RigidBody's engine state in
world coordinates: position, axis-angle orientation, linear and angular
velocity, and `awake` (0 while the engine has put it to sleep). A node that is
not a RigidBody is `X3D_ERR_TYPE`; a body the engine does not simulate (no
backend, physics disabled, not in an enabled collection, disabled or dropped)
is `X3D_ERR_NOT_FOUND`. A build without physics ignores `disable_physics`. The
browser WebAssembly build omits Jolt. See [Physics](subsystems/physics.md).

## H-Anim

| Function | Behavior |
|---|---|
| `x3d_hanim_name_count`, `x3d_hanim_name_get` | The HAnim 2.0 standard names (`X3D_HANIM_JOINTS`, `_SEGMENTS`, `_SITES`): name, parent in the full hierarchy and first level of articulation, in static storage. A Site name appends `_pt`, `_tip` or `_view`. |
| `x3d_session_hanim_mass` | §26.3.4 combined mass, centre of mass and inertia tensor (row-major, about the centre, world axes) of an HAnimHumanoid's `segments`, each placed by its first-path world transform as of the last tick (`humanoidMassProperties`). `X3D_ERR_TYPE` for another node. |
| `x3d_session_hanim_ik` | §26.3.3 stiffness-weighted CCD (`solveJointChainIK` with the scene's frame above the first joint): rotations that move an effector in the tip joint's frame toward a world target, root first, 4 floats each. The host writes them to the joints' `rotation`. `iterations` <= 0 uses 16 (at most 256); a negative `tolerance` uses 1e-4. Chains are limited to 4096 joints. |

`X3D_DIAGNOSTIC_HANIM` from `x3d_doc_validate` reports names and hierarchy
against the same tables. See [H-Anim](subsystems/hanim.md).

## Audio

Set `x3d_session_options.enable_audio` to a nonzero value to attach the built-in
DSP backend. The default is off, including for options structs that end before
this field. An audio-enabled tick updates the sound graph and listener pose.
Audio samples are computed only when the host calls
`x3d_session_render_audio(session, out, frames, channels, sample_rate)`.

| Parameter or result | Contract |
|---|---|
| `out` | Caller-owned storage for at least `frames * channels` floats, interleaved by frame. Stereo is left then right. |
| `frames`, `channels`, `sample_rate` | 1 to 16,384 frames, 1 to 32 channels, and a finite rate greater than zero and at most 384,000 Hz. |
| `X3D_OK` | Renders the first enrolled destination, as in the SDK's default `SoundSystem::renderChannels` call. With no destination, fills the buffer with zeros. |
| `X3D_ERR_ARGUMENT` | A required pointer is NULL, or a frame count, channel count or rate is out of range. |
| `X3D_ERR_UNSUPPORTED` | Audio was disabled at session creation. |

Each pull advances DSP state, including oscillator phase, even when several
pulls use the same scene timestamp. `x3d_session_tick` advances the scene clock
and delivers queued events. Spatialization follows the destination's graph and
the current scene listener. Output uses the SDK's speaker mixing rules for
mono, stereo, quad and 5.1 and discrete mixing for other widths. Output lanes
beyond the destination's channel capacity are silent. See
[Sound](subsystems/sound.md) for listener selection and mixing.

The adapter resolves audio URLs against the session's document directory. It
fetches WAV bytes through `resource_handler` with `X3D_RESOURCE_AUDIO`, or from
the local file system when no handler is set.
Movie audio and live audio input and output require additional host hooks in
the C++ SDK.

## Scripts

The library embeds at most one script engine, chosen when it is built with the
CMake cache variable `X3D_C_API_SCRIPT_ENGINE`:

| Value | Engine |
|---|---|
| `AUTO` (default) | QuickJS when `X3D_CPP_BUILD_QUICKJS` is on (the default), else Duktape when `X3D_CPP_BUILD_DUKTAPE` is on, else none |
| `QUICKJS` | QuickJS; requires `X3D_CPP_BUILD_QUICKJS` |
| `DUKTAPE` | Duktape (ES5); requires `X3D_CPP_BUILD_DUKTAPE` |
| `NONE` | No engine |

`x3d_script_engine()` returns `"quickjs"`, `"duktape"` or NULL. With
`x3d_session_options.scripts` nonzero the session runs every Script node,
including those in Inlines loaded later, and `Browser.createX3DFromString`
parses with the SDK's string scene factory. External Script urls go to the
`resource_handler` as `X3D_RESOURCE_SCRIPT`, or are read from the document's
directory without a handler. Without an engine, `scripts` makes
`x3d_session_create_with_options` return `X3D_ERR_UNSUPPORTED`. Engine and
limits are in [Script execution](subsystems/system-script.md).

`x3d_session_script_log(session, &buffer)` returns what the session's Scripts
wrote since the previous call: `Browser.print` output and the errors their
programs raised while loading or handling events, one `NAME: line` per line,
`NAME` being the Script's DEF name or `Script`. An engine error always starts a
line of its own. Each Script's log is bounded (`SaiContext` `logBytes`); output
past the bound is dropped. The buffer is empty when nothing was written; free it
with `x3d_buffer_free`.

With `scripts` set and `script_host` non-NULL, the session runs Scripts on an
ECMAScript host the embedder reaches instead of the linked engine: the
[script-host wire](../explanation/external-script-hosts.md) (language
`ecmascript`, one host per Script) travels through the callbacks. The browser
build uses it to run Scripts in Workers ([ADR-0111](../explanation/decisions/0111-page-engine-scripts.md)).
It needs a library built with X3DRC (`X3D_CPP_BUILD_X3DRC`) or the web build's
`x3d_viewer_pagejs`; otherwise `x3d_session_create_with_options` returns
`X3D_ERR_UNSUPPORTED`. The struct is copied; `user` must outlive the session.

| `x3d_script_host` member | Meaning |
|---|---|
| `struct_size` | `sizeof(x3d_script_host)` the caller was built with; at least through `user` |
| `open(user, &link)` | Start a host and name it in `link`; nonzero when it cannot start |
| `write(user, link, data, size, timeout_ms)` | Send all of `data`: `X3D_SCRIPT_IO_OK`, `TIMEOUT` (nothing sent), `BROKEN` (part sent) or `CLOSED` |
| `read(user, link, buffer, capacity, &size, timeout_ms)` | Copy at most `capacity` bytes that arrive within the timeout; `OK` with `size` > 0, or `TIMEOUT`, `BROKEN`, `CLOSED` |
| `close(user, link, kill)` | End the host; `kill` when it may be stuck in a call |
| `user` | Passed to every callback |
| `call_budget_ms` | A call that runs longer ends its host; the Script loads and initializes again at the next timestamp, state lost, at most 3 times a minute. 0: 2000 |

A negative timeout waits without limit. The callbacks run inside
`x3d_session_create_with_options`, `x3d_session_tick` and
`x3d_session_destroy` on the calling thread; a session call from one returns
`X3D_ERR_BUSY`.

Script world requests reach the host through two more options:

| Option | Effect |
|---|---|
| `world_url` | Copied. A matching `#DEF` selects the startup Viewpoint even with scripts disabled. A missing or ineligible name uses the normal default. Also supplies `Browser.getWorldURL()`. NULL means empty. |
| `browser_handler`, `browser_user` | Called inside `x3d_session_tick`, once per `Browser.loadURL` or `replaceWorld`, in call order, after the tick's cascade. NULL: those calls throw in script code |

| `x3d_browser_request` member | Meaning |
|---|---|
| `kind` | `X3D_BROWSER_LOAD_URL` or `X3D_BROWSER_REPLACE_WORLD` |
| `script` | The calling Script's handle, NULL unless it has a DEF name |
| `urls`, `parameters` | `LOAD_URL`: the url list in preference order and its parameters |
| `base_url` | Directory of the document that authored the Script |
| `world` | `REPLACE_WORLD`: pass to `x3d_world_document` during the callback. Else NULL |

`x3d_world_document(world, &doc)` returns the requested nodes as a new
document that shares no node with the session, keeping Script and PROTO
interface field values; ROUTEs are not carried. Its Inline and EXTERNPROTO
urls load through `resource_handler`, else the local file system, against
`base_url`. Make the next session from it after the tick returns; the callback
must not destroy the session it runs in.

## Ownership and threading

| Object or view | Lifetime and threading |
|---|---|
| Document | Free with `x3d_doc_free` or transfer via `x3d_session_create`. After argument checks, creation clears `*doc` even if construction fails. Serialize access to each document. |
| Tileset | Tick and destroy on the creating thread. The controller copies the inputs. Keep both handlers and their user data alive until destruction. A handler that ticks or destroys its own tileset gets `X3D_ERR_BUSY`. |
| Tile selection | Owned by the caller across ticks and tileset destruction. Its strings last until `x3d_tile_selection_free`. Documents obtained from it can outlive it. |
| Session | Call every session function on the creating thread. Finish callbacks before destroying the session. |
| Node | Borrowed from its session. Handles for an IMPORT alias whose binding is gone or replaced return `X3D_ERR_DETACHED`. Destroying the session ends the lifetime of all its handles. |
| Listener | The caller owns `user` and keeps it alive while the registration can run. Callback arguments last through the callback, including nested API calls. Callbacks return normally on the ticking thread. |
| Diagnostics, buffers, field values, meshes, deltas, materials, shader programs, lights, environments, projector, EnvironmentLight and generated cube map lists, particles, volumes, splats | Owned by the caller. Free each with its matching release function. Views remain valid until that result is freed, including across ticks and session destruction. A caller may hand an owned result to another thread after synchronizing the transfer. |
| Cancel | The caller frees it after every load and session that names it has finished. `x3d_cancel_request` and `x3d_cancel_reset` may run on any thread. |
| Resource handler `user` | The caller keeps it alive through `x3d_doc_load_memory_with_resources` and for the life of a session given the handler. The handler runs on the loading or ticking thread. |
| Browser request views | Every view in an `x3d_browser_request`, `world` included, lasts only through the callback. The document `x3d_world_document` returns is the caller's. |
| RenderedTexture views | `urls` and `base_url` from `x3d_session_rendered_texture` belong to the session and last until its next call of that function or `x3d_session_rendered_texture_environment`. |
| Last-error text | Thread-local, up to 1,023 bytes plus a terminating NUL. Copy it before the next status-returning call completes on the same thread. |

Release functions accept NULL. Outputs that receive an owned result must
refer to an empty slot or uninitialized storage. Release the previous result
before reusing its slot.

A host may exit with sessions, tilesets, documents and results still live: the
library runs no threads and no handle teardown at process exit, so unreleased
handles are leaked, not destroyed. The `x3d_c_exit_leak` behavior test (also
run under ASan and UBSan) and the Python binding test cover this.

## C++ SDK features without a C entry point

The C ABI reaches every host-facing feature except the ones below, which take
or return C++ types and stay in the C++ SDK
([ADR-0122](../explanation/decisions/0122-api-roles.md)):

| C++ SDK feature | What a C host has |
|---|---|
| Host-implemented `ScriptEngine`, `PhysicsBackend`, `AudioBackend`, `TextureResolver`, `FontShaper` and `GeoProjection` | The backends linked into the library (`x3d_script_engine`, `x3d_physics_backend`, `enable_audio`), an out-of-process Script host (`x3d_script_host`), and the resource, glyph and shader callbacks in `x3d_session_options` |
| Host-registered `System` objects and extension nodes (`x3d/ext.hpp`) | None |
| Typed node classes, `sdk::forEachNode` and `sdk::readField<T>` | Lookup by DEF name, field descriptions and tagged values ([Node and field introspection](#node-and-field-introspection)) |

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
| `X3D_ERR_UNSUPPORTED` | The field type or operation on that type is outside the C API, audio rendering was called with audio disabled, `scripts` was requested from a library built without an engine, or `script_host` from one built without external Script hosts. |
| `X3D_ERR_BUSY`, `X3D_ERR_THREAD` | A callback attempted to tick, extract, render audio, or destroy its own session, the shader validator made a session call, or a different thread attempted a session call. |
| `X3D_ERR_INTERNAL` | Unexpected SDK or adapter failure. |
| `X3D_ERR_SESSION_FAILED` | A previous tick, extraction or audio render failed after it started. Only destruction is available. |
| `X3D_PENDING` | The resource handler answered PENDING for an EXTERNPROTO the document needs. No document is returned; load again once the bytes arrive. |
| `X3D_ERR_CANCELLED` | An `x3d_cancel` was requested or `timeout_seconds` passed. The session stays usable. |

`X3D_C_API_VERSION` is the header's ABI major. `x3d_abi_version()` reports
the linked library's ABI major, and the shared library's `SOVERSION`
(`libx3d_c.so.6`) and ELF symbol version (`X3D_C_6`) are the same number. The
shared library exports exactly the functions the header declares, listed in
`adapters/c_api/x3d_c.map`. `adapters/c_api/abi/x3d_c_layout.json` records
the size, alignment and member offsets of every public struct on LP64 targets.
`scripts/c_abi_layout.py` (run by `tests/test_c_api_layout.py`) compares the
header with that record. The one allowed change is appending members to a
struct that starts with `struct_size`. A new major rewrites the record with
`--update`. Functions that only read a session take `const x3d_session *`.
Major 2 added fields to `x3d_texture_data`,
`x3d_material_data` and `x3d_session_options`, and the resource handler.
Major 3 appended `refresh_generation`, `border_width`, `texture_priority`,
`texture_compression`, the MultiTexture `multi_source`, `multi_function`,
`multi_color` and `multi_alpha`, and `components` to `x3d_texture_data`,
`vertex_attribute_count`, `fog_depths` and `color_alpha` to `x3d_mesh_data`,
`back_material_constraint_met` to `x3d_material_data`, `X3D_ALPHA_AUTO` to
`x3d_alpha_mode` (it was reported as OPAQUE), and the shader calls.
Major 4 appended `layer` and `target` to `x3d_environment_light_data`.
Major 5 added [3D Tiles](#3d-tiles), item metadata and feature property lookup,
added `x3d_camera_data.far_limited` and `x3d_tile_view.clip_depth`,
appended `point_sprite` to `x3d_material_data` and `world_to_falloff` to
`x3d_light_data`, and exposed the point-sprite texture matrix through
`x3d_texture_data.generated_transform`.
Major 6 added `far_limited` at byte offset 96 for reverse-Z projection.
This grew `x3d_camera_data` from 96 to 100 bytes and `x3d_layer_data` from
120 to 124 bytes. In `x3d_rendered_texture_data`, `write` moved from byte
offset 120 to 124. None of these structs has a leading `struct_size`.
Rebuild native clients and regenerate bindings before using ABI 6.
See the [C ABI decision](../explanation/decisions/0089-c-api-abi.md)
and [C embedding guide](../how-to/use-x3d-cpp-from-c.md).
