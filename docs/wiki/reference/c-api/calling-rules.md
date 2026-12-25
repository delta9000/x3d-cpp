---
title: "C API: calling rules"
summary: "What holds for every C ABI call: who frees what and how long it lasts, which thread may call, what a callback may do, what each status code means, and the default limits."
tags: [reference, c-api, sdk]
updated: 2026-12-25
related:
  - index.md
  - documents.md
  - sessions.md
  - ../../explanation/decisions/0125-caller-synchronized-sessions.md
---

# C API: calling rules

These rules hold for every call unless its page or header comment says
otherwise.

## Ownership and lifetimes

A call that writes an object or an `x3d_buffer` to its output gives it to the
caller, who releases it with the matching `x3d_*_free`. The call overwrites the
output without releasing what was there. Release functions accept NULL and do
not change `x3d_last_error()`.

| Object or view | Owner and lifetime |
|---|---|
| Document | The caller's, until `x3d_doc_free` or `x3d_session_create`. A rejected argument or missing feature leaves it usable; once construction starts, creation clears `*doc` even on failure. |
| Document node handle | The document's, until it is freed or consumed. |
| Session | The caller's, until `x3d_session_destroy`. |
| Node handle | The session's, until it is destroyed. A handle whose node has left the scene, or whose IMPORT alias is gone or replaced, returns `X3D_ERR_DETACHED`. |
| Diagnostics, buffers, field values, outlines, deltas, meshes, skins, materials, shader programs and translations, light, projector and cube map lists, environments, particles, volumes, voxels, splats | The caller's, each with its own release function. They are copies: views of them stay valid across ticks and session destruction, until the release. |
| Material from `x3d_material_back` | Part of the material it came from. Do not free it. |
| Movie | The caller's, until `x3d_movie_free`. The picture of `x3d_movie_frame_at` lasts until the next call with the movie. A session keeps what it needs of a movie it was given. |
| Tileset | The caller's, until `x3d_tileset_destroy`. It copies its inputs. |
| Tile selection | The caller's, across ticks and tileset destruction. Its strings last until `x3d_tile_selection_free`. Documents obtained from it can outlive it. |
| Type and field names | Until the session or document is freed. |
| DEF names, descriptions, ROUTE names, browser option values, the movie list and its urls | Until the next tick, edit or `x3d_session_write`. |
| Pick paths and their strings | Until the next pick, tick, edit or `x3d_session_write`. |
| `urls` and `base_url` of `x3d_session_rendered_texture_at` | The session's, until the next extraction, tick or edit. |
| Callback arguments | Until the callback returns, `x3d_browser_request.world` included. A listener's arguments also survive the API calls it makes. |
| Callback user data | The host's. Keep a listener's until it is removed, a session's or tileset's until destruction, and a load's until the load returns, or until the document or its session is gone with `defer_extern_protos`. |
| Cancel | The caller's. Free it after every load and session that names it has finished. |
| `x3d_last_error()` text and `x3d_last_error_line()` | Per thread, up to 1,023 bytes, until the next status-returning call on that thread completes. |

Disconnect [X3DRC](sessions.md#x3drc) or destroy listening sessions before
exit or unloading the library so their I/O threads stop. Other live handles
are leaked at process exit, where the library runs no handle teardown.

## Threads

The host synchronizes its calls
([ADR-0125](../../explanation/decisions/0125-caller-synchronized-sessions.md)):

| Object | Rule |
|---|---|
| Session, tileset | Any thread may call, one at a time. A call that meets another thread's call in progress returns `X3D_ERR_BUSY` and does nothing. Audio pulls and destruction follow the same rule. |
| Document | Any thread may use it, one at a time. Overlapping calls are not detected. |
| Movie | Any thread may use it, one at a time. An `x3d_movie_frame_at` that meets another returns `X3D_ERR_BUSY`. `x3d_movie_view` and `x3d_session_set_movie` may run at any time. |
| Calls without a session, such as `x3d_voxels_decode`, `x3d_shader_translate` and `x3d_tileset_frame_of` | Any thread at any time. |
| Owned results | Immutable, so several threads may read one at once. Hand it over with the host's own synchronization. |
| Splat handles | `x3d_splats_cut` and `x3d_splats_parents` may run on any thread, also while the session ticks. |
| Cancel | `x3d_cancel_request` and `x3d_cancel_reset` may run on any thread at any time. |

## Callbacks

Every callback runs on the thread inside the call that triggers it and must
return normally.

| Callback | Calls it may make on its session |
|---|---|
| Field listener, resource handler, Anchor handler, browser handler | Reads, field writes and events, input, views, picks, listener changes. `X3D_ERR_BUSY`: tick, snapshot, delta, audio, glTF export, `x3d_session_write`, visible bounds, glyph and text invalidation, `x3d_session_revalidate_shaders`, `x3d_session_set_movie`, viewer pose, room frames, scene edits, `x3d_session_dis_reopen`, X3DRC listen and disconnect, destroy. |
| Shader validator and stage compiler, glyph and text handlers, texture decoder, external geometry handler, Script host, `x3d_glb_options.image_handler` | `x3d_session_failure`. Every other session call returns `X3D_ERR_BUSY`. |
| Audio input handler, DIS handler | None. |
| `x3d_url_handler`, `x3d_url_list_handler` | They have no session, and may not use the document being read. |
| Tileset asset and Inline handlers | Any but a tick or the destruction of their own tileset, which return `X3D_ERR_BUSY`. |

A value that a callback writes during a tick is delivered at the next tick.

## Status codes

Every fallible call returns an `x3d_status`. Success clears
`x3d_last_error()`, and a failure sets it. After `X3D_ERR_PARSE`, `x3d_last_error_line()` gives the
[line](documents.md#lines-of-problems) where the text did not parse. A failed call clears its result
pointer or struct and leaves everything else as it was, unless it
fails the session. C++ exceptions do not leave the library.

| Status | Meaning |
|---|---|
| `X3D_OK` | The operation completed. |
| `X3D_ERR_ARGUMENT` | A missing, malformed or out of range argument, a node of another session or document, or a call that needs the callback it is meant for. |
| `X3D_ERR_IO` | A file could not be read, or the X3DRC port not opened. |
| `X3D_ERR_PARSE` | The input could not be parsed. |
| `X3D_ERR_LIMIT` | A [limit](#default-limits) or a caller's capacity was reached. |
| `X3D_ERR_MEMORY` | An allocation failed. |
| `X3D_ERR_NOT_FOUND` | No such name, index, path or live item ID, or the thing asked for is not authored. |
| `X3D_ERR_DETACHED` | The node is not in the session's scene. |
| `X3D_ERR_TYPE` | The wrong node type, or a value tag or field type that does not fit. |
| `X3D_ERR_NOT_WRITABLE`, `X3D_ERR_NOT_READABLE` | The field's access does not allow the operation, or it stores no value. |
| `X3D_ERR_UNSUPPORTED` | Not in this library (`x3d_get_build_info`), not enabled for this session (interaction, audio, extensions), or not possible for this kind of field or node. |
| `X3D_ERR_BUSY` | Another call is in progress on the session or tileset: another thread's, or the one that made this [callback](#callbacks). |
| `X3D_ERR_INTERNAL` | An unexpected failure inside the library. |
| `X3D_ERR_SESSION_FAILED` | A tick, extraction, audio render or edit failed after it started. Only `x3d_session_failure`, `x3d_session_x3drc_disconnect` and destruction still work. `x3d_session_failure` returns the first failure's status and text. |
| `X3D_PENDING` | The resource handler answered PENDING for something the load needs. Nothing is returned; load again once the bytes arrive. |
| `X3D_ERR_CANCELLED` | An `x3d_cancel` was requested or `timeout_seconds` passed. An existing session stays usable. |

Value 11, `X3D_ERR_THREAD` in earlier majors, is unused.

| Common case | Status |
|---|---|
| An index past the end, in any `_at` call | `X3D_ERR_NOT_FOUND` |
| An item ID that is not live, in any `x3d_session_item_*` call | `X3D_ERR_NOT_FOUND` |
| Particle, volume, splat or skin data of another kind of item | `X3D_ERR_ARGUMENT` |
| `x3d_session_item_shader` of an item without a program, or a mesh of an item without one | `X3D_ERR_NOT_FOUND` |
| An index list (`x3d_session_item_lights` and others) with too little capacity | `X3D_OK`: `count` is the total, and as many entries as fit are written |

## Default limits

| Limit | Default | Set by |
|---|---|---|
| Input bytes of a load, gzip expanded, over every document it reads | 256 MiB | `x3d_load_options.max_input_bytes` |
| Documents inside documents | 64 | `max_document_depth` |
| Built-in nodes created | 10,000,000 | `max_nodes` |
| PROTO instances | 1,000,000 | `max_proto_instances` |
| Inline loads | 10,000 | `max_inline_loads` |
| Elements or characters of one field value | 67,108,864 | `max_field_elements` |
| Field bytes copied by PROTO instances | 512 MiB | `max_cloned_field_bytes` |
| Views | 16 | Fixed |
| Extraction, tessellation, physics, voices | | [Session options](sessions.md#session-options), [physics](services.md#rigid-body-physics) |
| Script time and memory | | [Scripts](services.md#scripts) |
| Script log | 1 MiB per Script | Fixed |
| Audio pull | 16,384 frames, 32 channels, 384,000 Hz | Fixed |
| IK chain | 4,096 joints | Fixed |
| Tilesets | | [3D Tiles](../subsystems/3d-tiles.md#selection-and-limits) |

A session keeps the load limits of its document. Imported documents have the
default ones.

## Related

- [C API](index.md) and [Use x3d-cpp from C](../../how-to/use-x3d-cpp-from-c.md)
- [ADR-0125: Caller-synchronized sessions](../../explanation/decisions/0125-caller-synchronized-sessions.md)
