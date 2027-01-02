---
title: "C API: documents"
summary: "Load, validate, edit, import and write documents through the C ABI, bound the work of a load, and supply resource bytes."
tags: [reference, c-api, sdk]
updated: 2026-12-30
related:
  - index.md
  - ../subsystems/validation.md
  - ../subsystems/authoring.md
  - ../../explanation/decisions/0101-pending-inline-content.md
---

# C API: documents

Calls on an `x3d_doc` before it becomes a session. Status codes and ownership are on
[Calling rules](calling-rules.md), field value layouts on [C API](index.md#field-representations).

## Documents and diagnostics

Both loads take [`x3d_load_options`](#load-options-and-cancel); NULL keeps
every default.

| Function | Behavior |
|---|---|
| `x3d_doc_load_file` | Loads a file using SDK encoding detection, including gzip input. Its Inline and EXTERNPROTO files come from the local file system. `X3D_ERR_IO` for a file that cannot be read. |
| `x3d_doc_load_memory` | Reads a byte range as XML, ClassicVRML, or JSON. Gzip input is unpacked. `X3D_ENCODING_AUTO`, the default, sniffs the content. The `base_dir` option anchors relative includes, and with a `resource_handler` every Inline and EXTERNPROTO document comes from it. An empty input is `X3D_ERR_ARGUMENT`. |
| `x3d_cancel_create`, `x3d_cancel_request`, `x3d_cancel_reset`, `x3d_cancel_free` | A cancel flag for loads and sessions. `x3d_cancel_request` may be called from any thread. |
| `x3d_doc_validate` | Reports every [`sdk::validate`](../subsystems/validation.md) diagnostic without creating a session. Categories: `RANGE`, `PROTO`, `INLINE`, `READER` (unknown node, coerced value or profile token, cyclic USE), `VERSION`, `ROUTE`, `PROFILE` (a [size limit](../subsystems/validation.md#size-limits) is a warning), `DUPLICATE_META`, `UNUSED_PROTO`, `COORD_INDEX`, `HANIM`, `DEF_NAME`, `IMPORT` (import warnings only, see `x3d_doc_import_file`), and `SCRIPT`: an error per Script program (`sourceCode` or inline `ecmascript:` url entry) that the linked engine does not compile, "Script 'DEF': message" (none without an engine). |
| `x3d_session_hints` (minor 35) | Reports the [hints](../subsystems/validation.md#hints) of a running session: valid content without effect, each with `X3D_DIAGNOSTIC_CATEGORY_HINT` and `X3D_DIAGNOSTIC_SEVERITY_HINT`. Call it after the first `x3d_session_tick`. |
| `x3d_diagnostics_count`, `x3d_diagnostics_at` | Count or read diagnostics by zero-based index: `category`, `severity`, `message` and, since minor 29, [`line`](#lines-of-problems). |
| `x3d_doc_meta_count`, `x3d_doc_meta_at` | The head's `<meta>` statements in document order: `name`, `content`, `dir`, `http_equiv`, `lang` and `scheme`, empty when absent. Names may repeat. An index past the end is `X3D_ERR_NOT_FOUND`. |
| `x3d_doc_write` | Serializes the document as XML, ClassicVRML, or JSON. The buffer size excludes the trailing NUL. `X3D_ENCODING_AUTO` is `X3D_ERR_ARGUMENT`. |
| `x3d_doc_resource_urls` (minor 22) | Calls a handler with each url list the document loads something from, now or later, such as that of an Inline whose `load` is FALSE. The lists that an Anchor opens are left out, and so are urls that a Script's code names. Nothing is fetched. |
| `x3d_doc_write_with` (minor 16) | Serializes with `x3d_write_options`: the encoding, `significant_digits` for floating-point fields, and a `url_handler` that may give each url another text. It takes `X3D_ENCODING_VRML97` too, and then lists what VRML97 has no place for in the optional `omitted` diagnostics, category `X3D_DIAGNOSTIC_CATEGORY_OMITTED`. |
| `x3d_doc_fitting_profile` | The first of Core, Interchange, CADInterchange, Interactive, Immersive, MedicalInterchange and Full whose components cover the scene (`fittingProfile`), as a static name; `X3D_ERR_NOT_FOUND` when none does. |
| `x3d_doc_required_version` | The lowest X3D version whose nodes and fields cover the authored content (`requiredVersion`), 3.0 at least. |
| `x3d_doc_profile_shortfalls`, `x3d_shortfalls_count`, `x3d_shortfalls_at`, `x3d_shortfalls_free` | The components the scene uses above a profile (NULL: the declared one) plus the document's `component` statements, for its declared version (`profileShortfalls`): component, level and up to three node types. An unknown profile name is `X3D_ERR_ARGUMENT`. |
| `x3d_doc_import_file` | Imports a glTF, BVH or splat file as a document. See [Imported models](#imported-models). `X3D_ERR_IO` when the file cannot be opened, `X3D_ERR_PARSE` when no backend reads it. |
| `x3d_doc_import_gltf` | Imports glTF bytes a host fetched, in place (`importGltf`): nothing is written, relative uris resolve against `base_url`, external buffers come through the resource handler as `X3D_RESOURCE_KIND_INLINE` (`X3D_PENDING` while pending, `X3D_ERR_PARSE` without a handler), and images become texture urls the session resolves. |
| `x3d_doc_import_splats` | Imports the bytes of a splat capture a host fetched (`importSplats`). Minor 3. |
| `x3d_doc_free`, `x3d_diagnostics_free`, `x3d_buffer_free` | Release the respective results. |

### Imported models

`x3d_doc_import_file` reads glTF (`.gltf`, `.glb`), BVH and [splat captures](../subsystems/extract-splats.md#capture-files)
(`.spz`, `.ply`), as `importFile` does with the built-in backends. Assimp and USD are optional C++
backends.

| `x3d_import_options` | Sets |
|---|---|
| `backend` | `"gltf"`, `"bvh"` or `"splats"`. NULL or empty: by the file |
| `output_path` | Where the document will be written. Texture urls are relative to its directory |
| `assets_root` | Textures are written to `<assets_root>/assets/`. NULL: the output directory |
| `texture_root` | External textures are read only inside it. NULL: the model's directory |
| `no_textures` | Nonzero: no ImageTexture nodes and no files written |
| `hanim`, `autoplay`, `samples_per_interval`, `bvh_metres_per_unit`, `live_morphs` | As in [Asset import](../subsystems/asset-import.md) |

The optional warnings list holds `X3D_DIAGNOSTIC_CATEGORY_IMPORT` entries for content that could not
be mapped, values that were clamped or dropped, and textures that could not be read or written.

### Lines of problems

Minor 29 gives lines as numbers, counted from 1 in the unpacked text. The
messages [name them too](../subsystems/validation.md#message-format). 0 means there is no line to give.

| Where | Line |
|---|---|
| `x3d_diagnostic.line` | The statement or node in the document's own file; in the created text for `x3d_session_create_diagnostics`. A Script program that does not compile has the line of its Script. 0 for a problem in the file of an Inline or EXTERNPROTO, for one of the document as a whole (a component above the profile, a repeated `<meta>`), and for import, room and omitted-content warnings. |
| `x3d_resource_diagnostic.line` | The Inline in the world's own file. 0 for an Inline inside another file, and for Anchor reports. |
| `x3d_last_error_line()` | Where the reader stopped, after a load or `x3d_session_create_nodes` that returned `X3D_ERR_PARSE`. 0 after any other status, and for text with no syntax error, such as an empty scene or an unknown encoding. |

File paths, `base_dir` included, are UTF-8 on every platform
([File names on Windows](../build-and-tasks.md#file-names-on-windows)).

Validation success means the diagnostics are available. Inspect their severity
to determine whether the document has errors.

The severity of each category is on
[Validation](../subsystems/validation.md#diagnostics).

An unresolved IMPORT endpoint can bind when its Inline loads. Validation
covers the checks in the table. File loading and session Inline resolution use
the same local-file boundary. Relative URLs resolve from the file that declares
them. The top-level file's directory, or the memory loader's base directory,
bounds the entire include tree. The memory loader uses the working directory
at load time when `base_dir` is NULL or empty, and an empty base when the host
has no working directory (WebAssembly without a filesystem). A `base_dir` that
contains `://` is kept as written: it is a URL, and the base reported with
textures and Anchor activations, not a local directory.

### Urls of a written document

The `url_handler` is asked once for each entry of every url list: `url` and the fields that
end in `Url`, on nodes, in the fields a Script declares, in PROTO interfaces and instances,
and in EXTERNPROTO statements. An interface field with another name counts when IS leads to
such a field. The text is the entry as the document has it, so it may be relative, a `#`
name or a Script's own code. NULL keeps it. The handler is not asked for the fields of
unknown nodes, for urls in the code of a Script, or for an entry with an embedded NUL.

## Editing a document

These calls change an `x3d_doc` in place, as an authoring tool does; save it
with `x3d_doc_write`. A session consumes its document, so edit before
`x3d_session_create`. The edits go through
[SceneBuilder](../subsystems/authoring.md#scenebuilder).

| Function | Behavior |
|---|---|
| `x3d_doc_create_node` | A detached node of a built-in type, or an instance of a PROTO or EXTERNPROTO the scene declares. Unknown type: `ERR_ARGUMENT`; a declaration that cannot be expanded: `ERR_UNSUPPORTED`. |
| `x3d_doc_find_def` | The node a DEF name binds, else `ERR_NOT_FOUND`. |
| `x3d_doc_node_describe` | Type (the PROTO name for an instance), DEF name, whether it is a PROTO instance, whether it is reachable from a root. |
| `x3d_doc_set_def` | Binds a DEF name, following the ROUTEs that name the node. NULL or `""` removes it; `ERR_ARGUMENT` while a ROUTE or a second USE needs it, or when the name binds another node. |
| `x3d_doc_field_count`, `x3d_doc_field_at` | Reflected fields, then author-declared fields (Script, shader); a PROTO instance lists its interface. |
| `x3d_doc_get_field_text`, `x3d_doc_set_field_text` | A value as XML attribute text, in both directions. Malformed text: `ERR_PARSE`, value unchanged. Node fields: `ERR_TYPE`. Reading an inputOnly field: `ERR_NOT_READABLE`; an outputOnly one gives its initial value. Writing either: `ERR_NOT_WRITABLE`. |
| `x3d_doc_child_count`, `x3d_doc_child_at` | Nodes in a slot; a NULL parent names the root nodes. A field that holds no nodes: `ERR_TYPE`. |
| `x3d_doc_insert` | Puts a node at an index of a node field, or of the roots; an index past the end, such as `SIZE_MAX`, appends. An empty field takes the child's containerField. A full SFNode slot, a child that contains the parent, or a field that holds no nodes is `ERR_ARGUMENT`. A node already in the scene is shared (DEF/USE). |
| `x3d_doc_remove` | Takes the node at an index out of its slot. A node in the scene nowhere else loses its DEF binding and the ROUTEs, IMPORTs and EXPORTs that name it; the handle still names it, so it can be inserted again. No node at the index: `ERR_ARGUMENT`. |
| `x3d_doc_route_count`, `x3d_doc_route_at` | ROUTEs as DEF names and fields. |
| `x3d_doc_add_route` | Adds a ROUTE between two nodes in the scene, from an output to an input of the same type. Types that differ: `ERR_TYPE`; a field of the wrong direction or a node outside the scene: `ERR_ARGUMENT`; an unknown field: `ERR_NOT_FOUND`. `set_x` and `x_changed` name inputOutput `x`. An endpoint without a DEF gets a generated `_Type<n>` name. |
| `x3d_doc_remove_route` | Deletes the ROUTE at an index, `ERR_NOT_FOUND` when there is none. |

An `x3d_doc_node` belongs to its document and stays valid until
`x3d_doc_free`. The type and field names a call returns stay valid as long.
DEF names, in `x3d_doc_node_info` and `x3d_route_info`, last until the next
edit of the document.

A PROTO instance is one node: its fields are the interface, its body is not
reachable through these calls, and its node-valued interface fields are
`ERR_UNSUPPORTED`. Setting an interface field rebuilds the body from the
declaration; the instance's handle and DEF name follow the new body. An
instance out of the scene drops its body's peer nodes and internal ROUTEs, and
gets a fresh body when it is inserted again. Inserting into or removing from a
node field that a Script or shader declares is `ERR_UNSUPPORTED`.

## Load options and cancel

`x3d_load_options` bounds the work one load may do. `struct_size` is the
caller's `sizeof`. A zero field, or one past `struct_size`, keeps the default,
which for a limit is on
[Calling rules](calling-rules.md#default-limits). The work
counts cover every nested Inline and EXTERNPROTO document and every PROTO
expansion.

| Field | Effect |
|---|---|
| `encoding`, `base_dir`, `resource_handler`, `resource_user` | Apply to memory loads. A file load uses the file's own directory and the local file system. |
| `defer_extern_protos` | Memory loads may accept a pending EXTERNPROTO and attach it on a subsequent session tick. Keep the load resource callback and its user data valid until the document is freed or its session is destroyed. The default reports `X3D_PENDING` from the load. |
| `cancel` | A requested `x3d_cancel` stops the load with `X3D_ERR_CANCELLED`. |
| `timeout_seconds` | Above 0, the load stops with `X3D_ERR_CANCELLED` once that much time has passed. |
| `max_input_bytes`, `max_document_depth`, `max_nodes`, `max_proto_instances`, `max_inline_loads`, `max_field_elements`, `max_cloned_field_bytes` | Each count above its limit stops the load with `X3D_ERR_LIMIT`. `x3d_last_error` names the limit. `max_document_depth` counts documents inside documents. The nesting of nodes in one document has a fixed limit of 1,000, past which the load is `X3D_ERR_PARSE`. Raise `max_cloned_field_bytes` for a PROTO with large arrays that is instanced many times. |

A session keeps the limits of its document. They apply afresh to each document
it loads while it runs (an Inline, a GeoLOD tile, a deferred EXTERNPROTO with
the instances it expands, `x3d_world_document`), and to the text of
`x3d_session_create_nodes`. An Inline or EXTERNPROTO past a limit stays
unloaded and is reported in the diagnostics; the tick succeeds.

`x3d_session_options.cancel` governs a session. It stops
`x3d_session_create`. It is checked before each tick, which then changes
nothing, so queued events stay queued. It also stops snapshot and delta
walks. Each of these returns `X3D_ERR_CANCELLED`. A cancel requested from
another thread while a tick starts also leaves that tick without effect. After
a cancelled snapshot or delta, no item is live. `x3d_session_delta` returns
`X3D_ERR_CANCELLED` until a snapshot succeeds, for any view.
`x3d_cancel_reset` lets the governed operations run again.
A typical host requests the cancel from a watchdog
thread when a frame budget passes.

## Resource handler

The host can [adapt foreign geometry](render-feed.md#host-document-adaptation)
in the main document before a memory load and in fetched documents before
returning their bytes.

`x3d_resource_handler(user, url, kind, reply)` supplies bytes for a URL the runtime needs, through
the first two calls below.

| Argument | Contract |
|---|---|
| `url` | Fragment-free and resolved against the requesting document's base, which may be a URL. Its `..` segments are already applied, and percent escapes are left as written |
| `kind` | `X3D_RESOURCE_KIND_INLINE`, `_EXTERNPROTO`, `_TEXTURE`, `_MOVIE`, `_AUDIO`, `_SHADER`, `_FONT`, `_EXTERNAL_GEOMETRY`, `_SCRIPT` or `_METADATA`. A LoadSensor watching a GeoMetadata node uses `_METADATA` |

A host that confines a scene decodes the url and compares it with the root it allows; a search for
`..` is not enough. A URL with an embedded NUL fails before the callback, so the host never receives a
truncated URL, and the next candidate can still be tried.

| Reply call | Effect |
|---|---|
| `x3d_resource_reply_data(reply, data, size)` | Copies the bytes before it returns; NULL with size 0 is an empty resource, and a second call replaces the first. More bytes than the request allows return `X3D_ERR_LIMIT` and fail the request: a document load then stops with `X3D_ERR_LIMIT`, and a tileset records a content error. |
| `x3d_resource_reply_url(reply, final_url)` | Names the URL the bytes came from when it differs from the request, such as the end of a redirect chain. The relative URLs of the X3D, glTF or 3D Tiles document in the bytes resolve against it. |
| `x3d_resource_reply_refresh(reply, &number)` | 0, or for a request made by an [autoRefresh](../subsystems/system-asset-io.md#autorefresh) a number that is larger for a later refresh. A handler that caches fetches the url again when it is above the number of its cached answer (minor 10). |

The reply is valid until the handler returns.

| Return | Effect |
|---|---|
| `X3D_RESOURCE_STATUS_READY` | Uses the bytes in the reply. Without `x3d_resource_reply_data` the resource is empty. |
| `X3D_RESOURCE_STATUS_FAILED` | The next url candidate is tried. |
| `X3D_RESOURCE_STATUS_PENDING` | An Inline stays unloaded, with no diagnostic, and the session asks again on each later tick until the handler answers READY or FAILED. An EXTERNPROTO needed by an Inline makes that Inline pending. A Script url stays unloaded and is asked for again on later ticks. An EXTERNPROTO in the loaded document makes `x3d_doc_load_memory` return `X3D_PENDING` with no document; `x3d_last_error` lists the pending urls. |

An Inline url ending in `.gltf` or `.glb` (or a `data:model/gltf…` url) is
imported as a glTF model: its external buffers come through the handler as
`X3D_RESOURCE_KIND_INLINE`, and its images become texture urls (embedded images as
`data:` urls). See [Asset import](../subsystems/asset-import.md#inline-and-inlinegeometry-urls).

A host that fetches asynchronously, such as a browser, starts the fetch on the
first PENDING answer and keeps the bytes to answer later requests. On
`X3D_PENDING` from the loader it waits for those fetches and loads again. Pass
the same handler to the document loader and the session. See
[ADR-0101](../../explanation/decisions/0101-pending-inline-content.md).

## Related

- [C API](index.md) and [Use x3d-cpp from C](../../how-to/use-x3d-cpp-from-c.md)
- [Validation](../subsystems/validation.md) and [SceneBuilder](../subsystems/authoring.md#scenebuilder)
- [ADR-0101: Pending Inline content](../../explanation/decisions/0101-pending-inline-content.md)
