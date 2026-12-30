---
title: Python API
summary: Every class, method and record of the x3d_c Python package, which runs X3D scenes in a Python process.
tags: [reference, python, c-api, sdk]
updated: 2026-12-26
related:
  - ../how-to/use-x3d-cpp-from-python.md
  - subsystems/python-c-api.md
  - c-api/index.md
  - x3drc-python.md
---

# Python API

The names below are exported by `x3d_c`. To install the package and write a first
program, follow [Use x3d-cpp from Python](../how-to/use-x3d-cpp-from-python.md).
[Python C API binding](subsystems/python-c-api.md) covers library loading, threads,
lifetimes and calls to C functions that have no method here. To control a scene that
runs in another process, use the [X3DRC client](x3drc-python.md).

Methods that read a scene copy: their results stay valid after a tick or `close()`.
Matrices are column-major tuples of 16 floats, angles are radians and colours are 0 to 1.

## `Library`

`Library(path=None)` loads the C library.

| Member | Result |
|---|---|
| `load_file(path, *, resolver=None, load=None, session=None, validate=False)` | A running `Session`. The document and its first Inline and EXTERNPROTO files load from disk; the [resolver](#resolvers) serves what the session requests later. |
| `load_string(source, *, base_dir=None, resolver=None, load=None, session=None, validate=False)` | A running `Session` from XML, ClassicVRML, VRML97 or JSON, as `str` or `bytes`. The resolver serves the load and the ticks. Relative urls resolve from `base_dir`, by default the current directory. |
| `read_file(path, *, load=None)` | A `Document`, parsed and not running. |
| `read_string(source, *, base_dir=None, resolver=None, load=None)` | The same from text or bytes. |
| `import_file(path, **options)` | A `Document` from a glTF, BVH or splat file. Keywords set [`x3d_import_options`](c-api/documents.md#documents-and-diagnostics) members. Textures are written below the `output_path` directory unless `no_textures` is set. |
| `import_gltf(data, base_url='', *, name=None, resolver=None, **options)` | A `Document` from glTF or GLB bytes. The resolver supplies external buffers. Writes no files. |
| `import_splats(data, *, name=None)` | A `Document` from the bytes of an `.spz` or `.ply` splat capture. |
| `load_tileset(source, document_uri, *, resolver, inline_resolver=None, limits=TileLimits(), origin=OriginFrame())` | A [`Tileset`](#3d-tiles) from its JSON. |
| `create_cancel()` | A `Cancel` for the `cancel` option. |
| `build_info` | A `BuildInfo`. |
| `native` | The `ctypes.CDLL`, with every C function declared. |

`load` and `session` are [option mappings](#options).

With `validate=True`, `load_file`, `load_string` and `Document.open` validate
the document before starting the session. Errors raise `ValidationError`.
Warnings alone allow startup. If validation fails in `Document.open` the
document stays open. The default skips this extra check. `Session.rejected_routes()`
reports runtime binding failures separately.

## `Document`

A parsed scene that is not running. Close it, or use it in a `with` block.

| Member | Result |
|---|---|
| `validate()` | A tuple of `Diagnostic`, empty for a valid document. |
| `write(encoding='xml')` | Bytes in `"xml"`, `"classic"` or `"json"`. Another name raises `ValueError`. |
| `open(*, resolver=None, session=None, validate=False)` | A running `Session`. The document is then closed, unless the library refuses an option. Without a resolver the session keeps the one the document was read with. |
| `meta` | The head's `Meta` records. |
| `warnings` | `Diagnostic` records for what a model import could not map. |
| `close()` | Releases it. |
| `handle` | The native pointer. |

## `Session`

A running scene. Close it, or use it in a `with` block. Where a method takes a node,
pass a `Node` or a DEF name. An `item` is a placement ID from the last snapshot or
delta. A `view` is an index into the views of `set_views()`, and `None` is the viewer.

### Time and fields

Writes, events and input are queued, and the next tick delivers them.

| Member | Result |
|---|---|
| `tick(now_seconds)` | Advances to this absolute time. |
| `get_field(node, field)` | The field's [value](#field-values). |
| `set_field(node, field, value)` | Queues a write to an `inputOutput` field. |
| `post_event(node, field, value)` | Queues an event to an `inputOutput` or `inputOnly` field. |
| `listen(node, field, callback)` | Accepts an `inputOutput` or `outputOnly` field by its declared name, or an `inputOutput` one by its ROUTE source name like `translation_changed`. Calls `callback(value)` for each event of the field, inside the tick that delivers it. Returns a `Listener`. An exception from the callback comes out of that tick, after the tick completes. |
| `script_log()` | A `str` of what Scripts printed and the errors they raised since the last call, a line each. |
| `inline_diagnostics()` | A `ResourceDiagnostic` for each Inline that did not load, or loaded with warnings, since the last call. The first call has those of the load. |
| `close()` | Releases the session. |
| `handle` | The native pointer. |

### Nodes and edits

A parent of `None` means the root nodes. `insert()` without a field uses the child's
`containerField`; `children()` and `remove()` need the field of a parent. Edits apply at once, and the render feed follows at the next tick.
Edits below several parents before one tick make the next `delta()` list every item in `removed` and
again in `added`, with `replacement` set: [why, and how to avoid it](c-api/sessions.md#editing-a-running-scene).

| Member | Result |
|---|---|
| `node(def_name)` | The `Node` with this DEF name. |
| `find_path(path)` | The `Node` at a path such as `"Inline::Name"` or `"/roots/0/children/1"`. |
| `children(parent=None, field=None)` | The nodes of a node field, or the root nodes. |
| `create_nodes(source, capacity=256)` | Parses X3D text into at most `capacity` nodes outside the scene. |
| `hints()` | `Diagnostic` records of valid content that has no effect, such as an empty first view ([hints](subsystems/validation.md#hints)). Call it after the first `tick()`. |
| `create_diagnostics()` | `Diagnostic` records of what the last created text lost: dropped content, and ROUTEs that do not bind. |
| `insert(child, parent=None, field=None, index=None)` | Places a created node, or another use of one in the scene. Without an index it goes last. |
| `remove(parent, field, index)` | Takes out the node at `index`. |
| `edit(edits)` | Makes a list of `SceneEdit` records as one change of the scene, or none of them. A node that moves never leaves the scene, so its clocks run on. `X3DError.edit` is the index of a refused edit. |
| `write(node=None, encoding='xml', *, max_bytes=0, omitted=None)` | The running scene, or one node with what is below it, as bytes in `"xml"`, `"classic"` or `"json"`, with every change since it loaded. `omitted`, a list, receives a `Diagnostic` for each ROUTE the text cannot say. [What the text has](c-api/sessions.md#editing-a-running-scene). |
| `add_route(source, output, target, input)` | Adds a ROUTE. |
| `remove_route(source, output, target, input)` | Removes a ROUTE. |
| `rejected_routes()` | `Diagnostic` records for the authored ROUTEs that did not bind. |

### Render feed

| Member | Result |
|---|---|
| `snapshot(view=None)` | `RenderChanges` with every placement in `added`. Later deltas count from here. |
| `delta(view=None)` | `RenderChanges` since the last snapshot or delta. |
| `item_order()` | The placement IDs of the last extraction in scene order, the order to draw them in. |
| `item_transform(item)` | The world matrix. |
| `item_mesh(item, *, deformed=False)` | The `Mesh`. `deformed` gives an H-Anim skin in its current pose. |
| `item_material(item)` | The `Material`, the front one where faces differ. |
| `item_back_material(item)` | The `Material` of back faces, or `None` where the front one applies. |
| `item_textures(item, *, back=False)` | The `Texture` records of the front or back material. |
| `item_info(item)` | An `ItemInfo`: kind, layer, clipping and mesh identity. |
| `item_path(item)` | The nodes the placement comes from, a `PickStep` each, from a root node to its Shape: which node or Inline it belongs to. |
| `item_lights(item)` | Indices into `lights()` of those that reach the placement. |
| `item_metadata(item)` | `Metadata` nodes along the placement's path, outermost first. |
| `lights()` | The `Light` records of the last extraction. |
| `camera(layer=None)` | The bound viewpoint's `Camera`, or that of `layers()[layer]`. |
| `environment(layer=None)` | The `Environment`: Background, Fog and headlight. |
| `layers()` | The `Layer` records to draw, back to front. |
| `bounds()` | The world `Bounds` of every placement of the last extraction. |
| `write_glb(*, image_resolver=None, **options)` | The placements of the last snapshot or delta as GLB bytes; without one the file has no meshes. The resolver supplies image bytes, and urls stay urls without it. Keywords set [`x3d_glb_options`](c-api/render-feed.md#render-feed) members. |
| `render_audio(frames, channels=2, sample_rate=48000)` | The next interleaved samples as an `array('f')`. Needs the `enable_audio` session option. |

### Views and picking

| Member | Result |
|---|---|
| `set_surface(width, height, pixels_per_point=0)` | The size in pixels of the surface you draw on, 800 by 600 before the first call. `set_window_pointer()`, Layout pixel units and screen-sized text measure against it. 0 keeps the default density of 96/72 pixels to a point. |
| `set_views(views)` | Registers up to 16 `View` records before a tick. An empty list clears them. See [multiple views](c-api/views.md#multiple-views). |
| `pick(origin, direction, view=None)` | The nearest `PickHit` on a world ray, or `None`. With a view, its eye chooses the LOD levels and turns the Billboards. |
| `pick_pixel(view, x, y)` | The nearest `PickHit` through a pixel of a registered view, counted from the lower left, or `None`. |

### Remote control

Both raise `X3DError` with `Status.UNSUPPORTED` when the library has no X3DRC server.

| Member | Result |
|---|---|
| `x3drc_listen(policy)` | Lets [X3DRC clients](x3drc-python.md) control the session at `ws://127.0.0.1:<port>/x3drc` and returns the port. `policy` is the path of a [policy file](../how-to/x3drc-write-a-policy.md), or the policy as a dict. Each tick answers the clients, so keep ticking. |
| `x3drc_disconnect()` | Closes the listener and its clients. |

### Input and navigation

The pointer calls need an [`interaction`](c-api/sessions.md#interaction) session option,
`nav_key()` its `X3D_INTERACTION_NAVIGATION` bit and the other key calls its
`X3D_INTERACTION_SENSORS` bit. A tick takes one change of the button: a click is a call with
`button=True`, a tick, a call without it and a tick
([example](../how-to/use-x3d-cpp-from-python.md#point-click-and-walk)).

| Member | Result |
|---|---|
| `set_window_pointer(x, y, *, button=False, present=True, modifiers=0)` | Points at a pixel of the `set_surface()` size, counted from the top left. The ray comes from the session's own cameras. |
| `nav_key(direction, down)` | Presses or releases the key that walks `"forward"` or `"back"`, or turns `"left"` or `"right"`. It is held until released. |
| `set_pointer(origin, direction, *, screen=(0.5, 0.5), button=False, present=True, modifiers=0)` | Points along a world ray. `screen` is the cursor in the view, 0 to 1 from the lower left. |
| `pointer_target()` | A `PointerTarget`: what is under the pointer. |
| `key(character, down)` | Presses or releases a character key for the scene's KeySensors. It does not walk. |
| `action_key(code, down)` | Presses or releases a KeySensor action key, 1 to 20. |
| `modifier_key(which, down)` | Presses or releases shift (1), control (2) or alt (3). |
| `set_viewer_pose(camera_to_world)` | Places a tracked viewer with a rigid matrix. `None` returns to the viewpoint. |
| `navigation()` | A `Navigation` record. |
| `viewpoints()` | The `Viewpoint` records in document order. |
| `bind_viewpoint(index)` | Binds an entry of `viewpoints()` on the next tick. |

## `Node`

Valid while its session is open. Two `Node` objects are equal when they name the same node.

| Member | Result |
|---|---|
| `type` | The X3D node type, such as `"Transform"`. |
| `path` | The path that `find_path()` and X3DRC addresses take. |
| `fields` | A tuple of `Field`, author fields included. |
| `handle` | The native pointer. |

## `Metadata`

A metadata `Node` with four more members and `metadata[name]`, which returns the
child of that name or raises `KeyError`.

| Member | Result |
|---|---|
| `name`, `reference` | Those fields. |
| `value` | The elements of a leaf node, as a tuple. |
| `children` | The members of a MetadataSet, or the metadata of another node. |
| `feature_properties(feature_id)` | The row of a [3D Tiles property table](subsystems/3d-tiles.md#from-c-and-python). |

## `Listener`

| Member | Result |
|---|---|
| `remove()` | Ends the callback. Safe to repeat, including after successful session close. |

## `Cancel`

| Member | Result |
|---|---|
| `request()` | Stops the work it governs from any thread. That work raises `X3DError` with `Status.CANCELLED`. |
| `reset()` | Lets the work run again. |

## Field values

| X3D type | Python value |
|---|---|
| SFBool, numbers, SFTime | `bool`, `int` or `float` |
| SFString and enumerated tokens | `str`. Bytes that are not UTF-8 read as lone surrogates (`surrogateescape`) and write back unchanged. |
| Vectors, colours, rotations, quaternions, matrices | A tuple of the components in X3D order. A matrix is row by row here. |
| SFImage | `Image(width, height, components, pixels)`, with `pixels` as bytes |
| Any MF type | A tuple of the values above |
| SFNode, MFNode | None. Use `children()`, `insert()` and `remove()`. |

Writes take any sequence of the same shape. A value of the wrong type or length, or one its C type cannot hold,
raises `TypeError`, `ValueError` or `OverflowError` with the field's name and type.

## Options

`load` and `session` map member names of
[`x3d_load_options`](c-api/documents.md#load-options-and-cancel) and
[`x3d_session_options`](c-api/sessions.md#session-options) to values:

```python
from x3d_c import Library, abi

scene = Library().load_file("world.x3d", load={"max_nodes": 100_000},
                            session={"scripts": True, "interaction": abi.X3D_INTERACTION_ALL})
```

An unknown name raises `TypeError`, and a number the member cannot hold raises
`OverflowError`. A callback member takes a Python function with the arguments of the C
callback.

## Resolvers

A resolver is a callable `resolver(url, kind)`. It gets an absolute URL without a
fragment and a `ResourceKind`, and runs inside the call that needs the resource.

| Return | Effect |
|---|---|
| `bytes` | The resource. |
| `None` | Failed. The next url candidate is tried. |
| `PENDING` | Not here yet. An Inline is asked for again on later ticks. An EXTERNPROTO the document needs makes the load raise `X3DError` with `Status.PENDING`; load again once its bytes are there. |

An exception from a resolver comes out of the call that ran it.

## Errors

| Name | Content |
|---|---|
| `ValidationError` | A `ValueError` raised on opt-in validation failure. `diagnostics` contains all the document's `Diagnostic` records. |
| `X3DError` | A failed native call. `status` is a `Status`, `message` the library's text and `line` where a text did not parse, otherwise `None`. |
| `Status` | The [C status codes](c-api/calling-rules.md#status-codes) without `X3D_` and `ERR_`, such as `Status.NOT_FOUND`. |
| `TypeError`, `ValueError`, `OverflowError` | An argument Python can check before the call: its type, its length, or a number out of range. |
| `RuntimeError` | A closed session, or a node of one, was used, or a resolver called its own session. |

## 3D Tiles

[3D Tiles](subsystems/3d-tiles.md) describes tile selection, limits and metadata.

| Class | Member | Result |
|---|---|---|
| `Tileset` | `tick(views, maximum_error_pixels=16)` | A `TileSelection` for up to 16 `TileView` records. An empty list releases the resident tiles. |
| `TileSelection` | `contents` | A tuple of `TileContent`, the models to draw. |
| `TileSelection` | `pending` | Whether requests are outstanding. |
| `TileSelection` | `errors` | Why visible content could not load. |
| `TileContent` | `open_scene(*, resolver=None, session=None)` | A `Session` of this model alone. |
| `TileContent` | `document()` | A `Document` of this model alone. |
| `TileContent` | `placements` | A matrix for each place to draw it. |
| `TileContent` | `tileset_uri`, `uri`, `group`, `placement_count` | Where it came from, its content group or `None`, and the number of placements. |

A tileset and a selection also have `close()` and `handle`. Open the scenes of a
selection before closing it.

## Records

Frozen dataclasses. Integers named after a constant family hold the constants of that
prefix in `x3d_c.abi`, for example `abi.X3D_ALPHA_BLEND`. The records marked C copy
the C struct linked beside them, whose header comments define each member.

### Drawing

| Record | Members |
|---|---|
| `RenderChanges` | ID tuples `added`, `removed`, `updated_transform`, `updated_geometry`, `updated_skin_pose`, `updated_material`; flags `camera_changed`, `background_changed`, `fog_changed`, `lights_changed`; `truncated` when the walk stopped at a budget; `replacement` (`X3D_REPLACEMENT_`), why a delta replaced every placement ([reasons](subsystems/extract-deltas.md#replacement-reasons)), else 0. Apply `removed` before `added`, since IDs are reused. |
| `Mesh` | Flat `array('f')` streams `positions`, `normals`, `texcoords` (set 0), `colors` (RGBA), `tangents` (4 floats) and `fog_depths` (1 float), `None` when absent; `indices` as `array('I')`; `vertex_count`; `topology` (`X3D_TOPOLOGY_TRIANGLES`, `X3D_TOPOLOGY_LINES` or `X3D_TOPOLOGY_POINTS`); `ccw`, `solid`; `glyph_mesh` for Text quads; `color_alpha`; `texcoord_sets`, the `texcoord_set_count` sets that `Texture.texcoord_set` numbers; `vertex_attribute_count` |
| `Material` (C) | `model` (`X3D_MATERIAL_`). Phong: `diffuse`, `specular`, `ambient_intensity`, `shininess`. Physical: `base_color`, `metallic`, `roughness`. All: `emissive`, `occlusion_strength`, `normal_scale`, `transparency`, `alpha_mode` (`X3D_ALPHA_`), `alpha_cutoff`, `double_sided` (there is a back material, or a TwoSidedMaterial; `Mesh.solid` says whether back faces show), `has_back_material`, `back_material_constraint_met`, `texture_count`. Lines: `line_applied`, `line_type`, `linewidth_scale`. Points: `point_attenuation`, `point_size_scale`, `point_size_min`, `point_size_max`, `point_sprite`. Fill: `filled`, `hatched`, `hatch_color`, `hatch_style`. Volumes: `volume_box_default` |
| `Texture` (C) | `slot` (`X3D_TEXTURE_SLOT_BASE_COLOR` and on; `Appearance.texture` has that one beside any material), `source` (`X3D_TEXTURE_SOURCE_URL` and on), `urls`, `base_url`, `rgba` (bytes from the bottom row, or `None`), `width`, `height`, `depth`, `components`, `stages` (MultiTexture stages, cube faces or 3D slices), `target`, `refresh_generation`, `refresh` (differs from 0 when the host should load the urls again, past its cache), `movie` (the `key` of a MovieTexture in `x3d_session_movie_at`, else 0). Coordinates: `texcoord_set`, `has_tex_coord_gen`, `tex_coord_gen_mode` (`X3D_TEXGEN_`), `tex_coord_gen_parameter`, `generated_transform`, `texture3d_matrix`. Sampling: `repeat_s`, `repeat_t`, `repeat_r`, `boundary_mode` (`X3D_BOUNDARY_`), `border_color`, `border_width`, `mag_filter` (`X3D_MAG_`), `min_filter` (`X3D_MIN_`), `generate_mipmaps`, `anisotropic_degree`, `texture_priority`, `texture_compression` (`X3D_TEXTURE_COMPRESSION_`). MultiTexture: `multi_mode`, `multi_source`, `multi_function`, `multi_color`, `multi_alpha` |
| `ItemInfo` (C) | `kind` (`X3D_ITEM_KIND_MESH` and on), `role` (`X3D_ITEM_ROLE_VISUAL` or `X3D_ITEM_ROLE_COLLISION_PROXY`), `layer`, `viewport`, `clip`, `clip_planes`, `cast_shadow`, `beyond_visibility_limit`, `local_fog`, `render_target`, `bounds` in the item's own coordinates; `mesh_source` and `mesh_version`, equal for placements that share a mesh |
| `Bounds` (C) | `min`, `max`, `empty` |
| `Light` (C) | `type` (`X3D_LIGHT_`), `color`, `intensity`, `ambient_intensity`, `direction`, `location`, `attenuation`, `radius`, `beam_width`, `cut_off_angle`, `is_global`, `shadows`, `shadow_intensity`, `world_to_falloff` |
| `Camera` (C) | `view` (world to eye), `field_of_view` across the smaller side, `near_plane`, `far_plane`, `far_limited`, `ortho`, `ortho_extent` |
| `Layer` (C) | `ordinal`, `viewport` (left, right, bottom, top fractions), `pickable`, `active`, `headlight` |
| `Environment` (C) | `has_background`, `sky_color`, `sky_angle`, `ground_color`, `ground_angle`, `background_transparency`, `background_orientation`, `faces` (front, back, left, right, top and bottom `Texture`, `None` where not authored), `fog_type`, `fog_color`, `fog_visibility_range`, `headlight` |

[Shading an item](c-api/render-feed.md#shading-an-item) says how the members combine to a colour. The structs are in the [render feed](c-api/render-feed.md#render-feed) part of
[`x3d_c.h`](https://github.com/delta9000/x3d-cpp/blob/main/adapters/c_api/include/x3d/x3d_c.h).

### Views, input and picking

| Record | Members |
|---|---|
| `View` | `world_to_clip`, `eye` (a `ViewEye`; without one a perspective matrix gives its own centre), `pixels` (width and height), `zero_to_one` for a clip depth of 0 to w |
| `ViewEye` | `position`, `up` |
| `SceneEdit` | `kind` (`"insert"`, `"move"`, `"remove"`, `"remove_all"`, `"add_route"` or `"remove_route"`), `node`, `field`, the parent `into`, the sibling `before`; `leave`, the place a node with several goes from, as parent, field and index; for a ROUTE `to` and `to_field` |
| `PickHit` | `item_id` (`None` for a placement that no snapshot or delta has listed), `distance`, `point`, `normal`, the `Node`s `shape` and `geometry`, `path` (a `PickStep` for each node from a scene root to the shape). `shape.path` is the shape's path text. The nodes are `None` inside a StaticGroup, and `geometry` for particles |
| `PickStep` | `node`, `def_name`, its place in the step before as `field` and `index` (`field` is empty for a root node), `enters_inline`, `proto_name` ([meaning](c-api/sessions.md#selecting-placements)) |
| `PointerTarget` (C) | `hit`: something is there; `point` in the world; `sensor` and `anchor`: a press would reach a pointing-device sensor or an Anchor; `description`, a `str`, of the sensor, else of the Anchor |
| `Navigation` (C) | `mode` (`X3D_NAV_MODE_`), `offered_modes`, `speed`, `avatar_size`, `visibility_limit`, `near_distance`, `far_distance`, `bound_viewpoint` (an index into `viewpoints()`, or -1) |
| `Viewpoint` (C) | `node`, `description`, `type`, `bound`, `def_name`, `pose` (to the world, column-major, without the user's moves) |

### Documents and nodes

| Record | Members |
|---|---|
| `Field` | `name`, `type` (a `FieldType`, or `None` for one the C API cannot carry), `access` (`X3D_ACCESS_`) |
| `Image` | `width`, `height`, `components`, `pixels` |
| `Diagnostic` (C) | `category` (`X3D_DIAGNOSTIC_CATEGORY_`), `severity` (`X3D_DIAGNOSTIC_SEVERITY_`), `message`, `line` ([0 when unknown](c-api/documents.md#lines-of-problems)) |
| `ResourceDiagnostic` (C) | `reason` (`X3D_RESOURCE_REASON_`, [meaning](c-api/sessions.md#load-reports)), `source_url`, `url`, `node_type`, `node_def`, `field`, `detail`, `line` |
| `Meta` (C) | `name`, `content`, `dir`, `http_equiv`, `lang`, `scheme` |
| `BuildInfo` (C) | `abi_major`, `abi_minor`, `sdk_version`, `script_engine`, `physics_backend` (`None` without one), `features` (`X3D_FEATURE_` bits) |

### Tiles

| Record | Members |
|---|---|
| `TileView` | `eye` in world coordinates, `vertical_fov`, `height_pixels`, `world_to_clip`, `zero_to_one` |
| `OriginFrame` | `origin`, a geocentric point in metres; `basis`, optional east, up and south vectors as 9 numbers |
| `TileLimits` | `json_bytes`, `content_bytes`, `resident_bytes`, `tiles`, `depth`, `children`, `instances`, `points`, `requests_per_tick`, `in_flight_requests`, `subtree_bits`, `metadata_values`. Zero keeps the [default](subsystems/3d-tiles.md#selection-and-limits). |

## Enumerations and constants

| Name | Content |
|---|---|
| `FieldType` | The X3D field types, such as `FieldType.SFVEC3F` |
| `ResourceKind` | What a resolver is asked for, such as `ResourceKind.TEXTURE` |
| `ResourceStatus` | `READY`, `PENDING` and `FAILED`, for C callbacks |
| `PENDING` | `ResourceStatus.PENDING`, a resolver's answer |
| `X3D_C_API_VERSION` | The ABI major this package binds |
| `abi` | The module with every C struct, callback type and constant |
