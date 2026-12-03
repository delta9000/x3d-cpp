---
title: C API
summary: Look up the C ABI functions, field representations, ownership rules, and status codes.
tags: [reference, c-api, sdk]
updated: 2026-12-02
related:
  - ../how-to/use-x3d-cpp-from-c.md
  - ../explanation/decisions/0089-c-api-abi.md
---

# C API

Include `<x3d/x3d_c.h>` from C99 or C++. Set
`X3D_CPP_BUILD_C_API=ON` to build and install the adapter. The `dev` preset
enables it. The CMake package exports `x3d_cpp::c_api` and
`x3d_cpp::c_api_static`. A static consumer needs a C++ linker and the SDK
implementation libraries. With `X3D_CPP_SHARED_NODES=ON`, the shared adapter
loads the SDK runtime libraries beside it. With `X3D_CPP_SHARED_NODES=OFF`,
the shared adapter embeds the SDK implementation.

## Functions

### Documents and diagnostics

| Function | Behavior |
|---|---|
| `x3d_doc_load_file` | Loads a file using SDK encoding detection, including gzip input. |
| `x3d_doc_load_memory` | Reads a byte range as XML, ClassicVRML, or JSON. `X3D_ENCODING_AUTO` sniffs the content. The optional base directory anchors relative includes. |
| `x3d_doc_validate` | Collects parse diagnostics and checks ROUTEs without creating a session. |
| `x3d_diagnostics_count`, `x3d_diagnostics_get` | Count or read diagnostics by zero-based index. |
| `x3d_doc_write` | Serializes the document as XML, ClassicVRML, or JSON. The buffer size excludes the trailing NUL. |
| `x3d_doc_free`, `x3d_diagnostics_free`, `x3d_buffer_free` | Release the respective results. |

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
at load time when `base_dir` is NULL or empty.

### Sessions, fields, and listeners

| Function | Behavior |
|---|---|
| `x3d_session_create` | Consumes the document and starts a session with standard runtime behavior. |
| `x3d_session_tick` | Advances to a finite, nondecreasing time in seconds. Equal timestamps are allowed. |
| `x3d_session_destroy` | Frees the session and invalidates its node handles and listener IDs. |
| `x3d_session_find_def` | Resolves a case-sensitive scene DEF name or a currently bound IMPORT alias. |
| `x3d_session_get_field` | Copies a readable field by its exact reflected X3D name. |
| `x3d_field_value_view`, `x3d_field_value_free` | Borrow the typed data from a read result, or release the result. |
| `x3d_session_set_field` | Queues a value for an `inputOutput` field. |
| `x3d_session_post_event` | Queues a value for an `inputOnly` or `inputOutput` field. |
| `x3d_session_add_field_listener` | Registers a callback for observed writes to a readable `inputOutput` or `outputOnly` field. Returns a session-local ID. |
| `x3d_session_remove_field_listener` | Removes the registration identified by the ID. |

Field functions accept generated and author-declared reflected names. For an
expanded PROTO instance, field lookup uses the expanded primary node. Use
`translation` for a Transform's `inputOutput` field, and `set_fraction`
for a PositionInterpolator's actual `inputOnly` field. Input calls copy
their data before returning. Delivery goes through the SDK cascade on the
next tick. A successful call confirms queueing. An input filter can reject
delivery, or a binding can detach before delivery.

Each listener receives the stored field value at the point the SDK reports
the write. A callback may read fields, enqueue inputs for the following
tick, and add or remove listeners. For each write, callbacks run in
registration order. Removing a listener takes effect immediately, and a
listener added during a callback starts with subsequent writes. A detached
binding stops sending notifications. Its registration can still be removed
by ID.

### Render feed

| Function | Behavior |
|---|---|
| `x3d_session_snapshot` | Starts a fresh baseline and returns all live placement IDs in `added`. |
| `x3d_session_delta` | Returns changes from the latest tick. The first call returns a baseline. Repeated calls without a tick return an empty delta. |
| `x3d_delta_view`, `x3d_delta_free` | Borrow the arrays and flags, or release the delta. |
| `x3d_session_item_count` | Counts live placements in the last extraction. Before extraction, the count is zero. |
| `x3d_session_item_transform` | Copies a placement's column-major world matrix to 16 caller-supplied floats. |
| `x3d_session_item_mesh` | Acquires the placement's immutable local-space mesh. |
| `x3d_session_item_deformed_mesh` | Acquires the placement's mesh after HAnim skin deformation; the base mesh for an unskinned placement. |
| `x3d_session_item_render_target` | Returns 0 for a main-scene placement, or the target key of the RenderedTexture whose scene holds it. |
| `x3d_mesh_view`, `x3d_mesh_free` | Borrow mesh arrays and topology, or release the mesh. |
| `x3d_mesh_texcoord_set` | Borrows texture coordinate set *n* (2 floats per vertex). |
| `x3d_session_item_material` | Copies the placement's material, its textures and its back material. |
| `x3d_material_view`, `x3d_material_texture`, `x3d_material_texture_stage`, `x3d_material_back`, `x3d_material_free` | Borrow material parameters, a texture, a texture's stage, or the back material, or release the copy. |
| `x3d_session_camera` | Copies the navigation layer's camera: view matrix, field of view, clip planes, and OrthoViewpoint extents. |
| `x3d_session_lights`, `x3d_lights_count`, `x3d_lights_get`, `x3d_lights_free` | Copy the extracted lights in world space, read one, or release the copy. |
| `x3d_session_item_lights` | Writes the indices of the lights that reach a placement into a caller buffer and reports the total. |
| `x3d_session_environment`, `x3d_environment_view`, `x3d_environment_face`, `x3d_environment_free` | Copy the bound Background (colours, angles, transparency, orientation and panorama faces), Fog, and NavigationInfo headlight, or release the copy. |

Read a delta after each tick. Apply removals first because an ID can occur in
both `removed` and `added`. IDs may have gaps and can be reused on rebuild.
Use the live IDs from the snapshot and deltas for item lookup.

| Mesh array | Contents |
|---|---|
| `positions`, `normals` | 3 floats per vertex. `normals` is NULL when the geometry has none. |
| `indices`, `topology`, `ccw`, `solid` | Triangle, line or point indices and the face rules. |
| `texcoords`, `texcoord_set_count` | Set 0, 2 floats per vertex, or NULL. A texture's `texcoord_set` names the set it samples. |
| `colors` | RGBA per vertex, or NULL. Per-vertex colour replaces the material's diffuse or base colour. |
| `tangents` | X3D 4.1 `Tangent`: xyz and the bitangent sign per vertex, or NULL. |
| `glyph_mesh` | 1 for Text glyph quads, whose texture coordinates locate glyphs in the host's atlas. |

| Texture source | What the descriptor carries |
|---|---|
| `X3D_TEXTURE_URL`, `X3D_TEXTURE_MOVIE` | `urls` resolved against `base_url`. `rgba` is set only when a texture resolver decoded the image; the adapter installs none. |
| `X3D_TEXTURE_PIXELS` | PixelTexture pixels as RGBA8 rows from the bottom. |
| `X3D_TEXTURE_MULTI` | One stage per MultiTexture stage, each with its `multi_mode`. |
| `X3D_TEXTURE_CUBE` | ComposedCubeMapTexture faces as stages 0–5; ImageCubeMapTexture as `urls`. |
| `X3D_TEXTURE_GENERATED_CUBE`, `X3D_TEXTURE_RENDERED` | The face or image size and a `target` key. The host draws the image. Placements inside a RenderedTexture's scene report that key from `x3d_session_item_render_target`. |
| `X3D_TEXTURE_3D` | PixelTexture3D voxels as RGBA8 with `depth` slices, ComposedTexture3D slices as stages, or ImageTexture3D `urls`. |

The C feed does not expose layers and viewports, the camera, Background and
Fog of a RenderedTexture's own scene, LocalFog scopes, texture transforms
applied outside the mesh, projectors, or particle and splat data. A host that
needs them uses the C++ SDK.

The change flags have the following meanings.

| Signal | When it is set |
|---|---|
| `updated_material`, `updated_skin_pose` | The listed placements have material or skin changes. Read them again with `x3d_session_item_material` or `x3d_session_item_deformed_mesh`. |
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
| SF/MFEnum | `x3d_string` | 1 per token, read and listen only |

SFNode, MFNode, SFImage, and MFImage are unavailable through the field API.
The C adapter attaches no script
engine, audio or physics backend, or interactive input system. It uses the
SDK defaults for texture decoding and asset resolution outside local
document includes.

## Ownership and threading

| Object or view | Lifetime and threading |
|---|---|
| Document | Free with `x3d_doc_free` or transfer via `x3d_session_create`. After argument checks, creation clears `*doc` even if construction fails. Serialize access to each document. |
| Session | Call every session function on the creating thread. Finish callbacks before destroying the session. |
| Node | Borrowed from its session. Handles for an IMPORT alias whose binding is gone or replaced return `X3D_ERR_DETACHED`. Destroying the session ends the lifetime of all its handles. |
| Listener | The caller owns `user` and keeps it alive while the registration can run. Callback arguments last through the callback, including nested API calls. Callbacks return normally on the ticking thread. |
| Diagnostics, buffers, field values, meshes, deltas, materials, lights, environments | Owned by the caller. Free each with its matching release function. Views remain valid until that result is freed, including across ticks and session destruction. A caller may hand an owned result to another thread after synchronizing the transfer. |
| Last-error text | Thread-local, up to 1,023 bytes plus a terminating NUL. Copy it before the next status-returning call completes on the same thread. |

Release functions accept NULL. Outputs that receive an owned result must
refer to an empty slot or uninitialized storage. Release the previous result
before reusing its slot.

## Status codes and version

All fallible calls return an `x3d_status`. A successful call clears
`x3d_last_error()`. A failed call sets it to a diagnostic message. Caller
logic can branch on the status code. C++ exceptions are contained within
the adapter.

| Status | Meaning |
|---|---|
| `X3D_OK` | Operation completed. |
| `X3D_ERR_ARGUMENT` | Missing or malformed argument, including a node from another session. |
| `X3D_ERR_PARSE` | Input could not be read or parsed. |
| `X3D_ERR_LIMIT`, `X3D_ERR_MEMORY` | A resource limit or allocation failure prevented the operation. |
| `X3D_ERR_NOT_FOUND`, `X3D_ERR_DETACHED` | A name, index, or ID is missing, or a node handle's binding has detached. |
| `X3D_ERR_TYPE` | The value tag differs from the supported field's type. |
| `X3D_ERR_NOT_WRITABLE`, `X3D_ERR_NOT_READABLE` | The field's access disallows the operation, or the field has no stored value to read. |
| `X3D_ERR_UNSUPPORTED` | The field type or operation on that type is outside the C API. |
| `X3D_ERR_BUSY`, `X3D_ERR_THREAD` | A callback attempted to tick, extract, or destroy its own session, or a different thread attempted a session call. |
| `X3D_ERR_INTERNAL` | Unexpected SDK or adapter failure. |
| `X3D_ERR_SESSION_FAILED` | A previous tick or extraction failed after it started. Only destruction is available. |

`X3D_C_API_VERSION` is the header's ABI major. `x3d_abi_version()` reports
the linked library's ABI major. See the [C ABI decision](../explanation/decisions/0089-c-api-abi.md)
and [C embedding guide](../how-to/use-x3d-cpp-from-c.md).
