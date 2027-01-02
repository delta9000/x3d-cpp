---
title: "C API: sessions"
summary: "Create and tick a session through the C ABI, read and write fields, listen for changes, drive interaction and pick placements."
tags: [reference, c-api, sdk]
updated: 2026-12-26
related:
  - index.md
  - views.md
  - render-feed.md
  - ../subsystems/system-navigation.md
  - ../subsystems/system-pointing.md
---

# C API: sessions

A session consumes a document and runs it. Status codes, ownership,
threads and callbacks are on [Calling rules](calling-rules.md), field value layouts on
[C API](index.md#field-representations); host views are on
[Views and visibility](views.md) and the per-frame data on [Render feed](render-feed.md).

## Sessions, fields, and listeners

| Function | Behavior |
|---|---|
| `x3d_session_create` | Starts a session that runs the document, with [`x3d_session_options`](#session-options) or, for NULL, standard runtime behavior. A rejected argument or a feature the library lacks leaves the document usable. Construction edits the scene in place, so once it starts the document is consumed and `*doc` cleared, on failure too. |
| `x3d_session_tick` | Advances to a finite, nondecreasing time in seconds. Equal timestamps are allowed; another time is `X3D_ERR_ARGUMENT`. `X3D_ERR_CANCELLED` changes nothing. Any other failure ends the session: later calls return `X3D_ERR_SESSION_FAILED`. |
| `x3d_session_tick_timed` | The same, filling `x3d_tick_timings` with the milliseconds spent in systems and the cascade, post-cascade hooks, transforms and bounds (`TickTimings`). Only the timed entry measures phases. |
| `x3d_session_render_audio` | Pulls interleaved samples from an audio-enabled session. See [Audio](services.md#audio). |
| `x3d_session_set_views` | Registers the [host's views](views.md#multiple-views) before a tick. |
| `x3d_session_destroy` | Runs each Script's `shutdown()`, frees the session and invalidates its node handles and listener IDs. Works on a failed session; `X3D_ERR_BUSY` from a callback. A session call from a handler that a `shutdown()` reaches is `X3D_ERR_BUSY` too. |
| `x3d_session_failure` | The status and text of the failure that ended the session, or `X3D_OK` and an empty message. Free the message in both cases. |
| `x3d_session_find_def` | Resolves a case-sensitive scene DEF name or a currently bound IMPORT alias. StaticGroup descendants, and nodes that have left the scene, return `X3D_ERR_NOT_FOUND`. |
| `x3d_session_node_path`, `x3d_session_find_path` | A node's [`NodePath`](../subsystems/execution-context.md#node-identity-and-paths) as text, and the node a path text names. The text is `[inline '::']* name` for a DEF or IMPORT AS name (Inline contexts by DEF, outermost first) or `/roots/n(/field/n)*` for a position from the root nodes; names write `:` `$` `/` `%` `#` `[` `]` as `%XX`. X3DRC addresses use the same text. Malformed text is `X3D_ERR_ARGUMENT`; an unreachable node, one that has left the scene, an empty position or a StaticGroup descendant is `X3D_ERR_NOT_FOUND`. |
| `x3d_session_inline_diagnostics` | Inline load reports appended since the host's cursor (start at 0 to include parse-time reports), advancing the cursor. Deferred loads report during ticks. [What a report says](#load-reports). |
| `x3d_session_anchor_diagnostics` | Every in-scene `#Viewpoint` an Anchor activation missed, in activation order. |
| `x3d_session_route_report` | How many authored ROUTEs are bound (`routes().routesAdded`) and an `x3d_diagnostics` list of the rejected ones, each "ROUTE a.b TO c.d: reason" in category `ROUTE`. ROUTEs to an IMPORTed node join when its Inline loads. A ROUTE naming an unknown node counts in neither; `x3d_doc_validate` reports it. Either output may be NULL, not both. |
| `x3d_resource_diagnostics_count`, `x3d_resource_diagnostics_at`, `x3d_resource_diagnostics_free` | Read a report list: `reason` (`X3D_RESOURCE_REASON_UNRESOLVED`, `_PENDING`, `_MALFORMED`, `_UNSUPPORTED`, `_CYCLE`, `_SOURCE`, `_CAPABILITY_MISMATCH`, `_INTERFACE_MISMATCH`), `source_url`, `url`, `node_type`, `node_def`, `field`, `detail` and, since minor 29, [`line`](documents.md#lines-of-problems), borrowed until the list is freed ([ADR-0079](../../explanation/decisions/0079-resource-requests-and-typed-diagnostics.md)). |
| `x3d_session_get_field` | Copies a readable field by its exact reflected X3D name. |
| `x3d_field_value_view`, `x3d_field_value_free` | Borrow the typed data from a read result, or release the result. |
| `x3d_session_set_field` | Queues a value for an `inputOutput` field. |
| `x3d_session_post_event` | Queues a value for an `inputOnly` or `inputOutput` field. |
| `x3d_session_add_field_listener` | Registers a callback for observed writes to a readable `inputOutput` or `outputOnly` field. Returns a session-local ID. |
| `x3d_session_remove_field_listener` | Removes the registration identified by the ID. |

### Load reports

An Inline that cannot load leaves its place empty and adds a report.

| `reason` | Cause | `url` | `detail` |
|---|---|---|---|
| `X3D_RESOURCE_REASON_UNRESOLVED` | No url gave a file | The url as authored, or empty for a list of several | `could not load 'room.x3d'` |
| `X3D_RESOURCE_REASON_MALFORMED` | A file arrived and is not X3D that parses. The first such url of the list is named | The url as authored | The parser's message: `could not load 'room.x3d', which is malformed (XML: end tag </Scene> does not match <Group> ...)` |
| `X3D_RESOURCE_REASON_CYCLE` | The file is loading already, further out | The file | |
| `X3D_RESOURCE_REASON_SOURCE` | The file loaded, and something in it was dropped or repaired | The file | The reader's message |
| `X3D_RESOURCE_REASON_CAPABILITY_MISMATCH`, `_INTERFACE_MISMATCH` | The file asks for more than the world's profile and components, or a PROTO has other fields than declared | The candidate | |

A url that is still `X3D_RESOURCE_STATUS_PENDING` has no report. `x3d_doc_validate` reports the EXTERNPROTOs that did not load.

### Session options

`struct_size` is the caller's `sizeof(x3d_session_options)`. A zero field, or one
past it, keeps the default. Each callback has a `*_user` pointer passed back to it.

| Field | Effect |
|---|---|
| `interaction` | `X3D_INTERACTION_*` bits: what the session does with the host's pointer and keys ([Interaction](#interaction)) |
| `anchor_handler` | Decides each external url of an Anchor activation ([Interaction](#interaction)) |
| `emit_collision_proxies` | Emits §37 collision geometry as collision-proxy items |
| `resource_handler` | Fetches Inline documents loaded at run time, LoadSensor resources, Script urls, shader part urls, audio and external geometry ([Resource handler](documents.md#resource-handler)) |
| `cancel` | Governs creation, ticks and extraction ([Load options and cancel](documents.md#load-options-and-cancel)) |
| `scripts`, `script_host`, `world_url`, `browser_handler` | Run Script nodes on the linked engine or an embedder's host ([Scripts](services.md#scripts)) |
| `shader_validator`, `shader_stage_compiler` | Check shader programs ([Shader programs](render-feed.md#shader-programs)) |
| `glyph_handler` | Supplies Text glyph metrics ([Text glyphs](render-feed.md#text-glyphs)) |
| `text_handler` | Shapes whole lines of Text (minor 12, [Shaped lines](render-feed.md#shaped-lines)) |
| `script_call_budget_ms`, `script_memory_bytes`, `script_total_memory_bytes`, `browser_name`, `browser_version` | Limits of the linked engine and what `Browser` reports ([Scripts](services.md#scripts)) |
| `script_tick_budget_ms`, `browser_options`, `browser_option_count`, `rendering_properties` | The time of all Scripts in one tick, and [what Scripts and the host share](services.md#the-browser-object) (minor 10) |
| `start_time` | The time in seconds at which the session starts (minor 19): what a Script's `initialize()` reads, and the earliest time of a tick. Set it when ticks carry [the time of day](../subsystems/system-time.md#time-origin-absolute-epoch-vs-application-relative) |
| `disable_physics`, `physics_fixed_step`, `physics_max_substeps`, `physics_max_frame`, `physics_max_bodies`, `physics_worker_threads`, `report_contacts` (minor 31) | [Rigid-body physics](services.md#rigid-body-physics): opt out, clock and capacity |
| `enable_audio`, `max_voices` | Attaches the built-in DSP backend, and how many sounds it plays at once ([Audio](services.md#audio)) |
| `audio_input_handler` | The sound of microphones and streams ([Audio](services.md#audio)). Minor 17 |
| `dis_handler` | Which addresses the DIS nodes may use ([DIS](services.md#dis)). Minor 17 |
| `max_walk_visits`, `max_mesh_vertices` | Node visits of one extraction walk (1,000,000), and vertices of one geometry (64,000,000), past which it has no item. Either limit sets `x3d_render_changes.truncated` |
| `max_scene_vertices` | Vertices of all the distinct meshes the session keeps (64,000,000, minor 8). Geometry that does not fit has no item and sets `truncated` ([Walk limits](../subsystems/extract.md#walk-limits)) |
| `sphere_rings`, `sphere_segments`, `radial_slices` | Tessellation of Sphere (16 bands by 16 segments) and of Cone and Cylinder (24 segments). More than 4096 is `X3D_ERR_ARGUMENT` |
| `external_geometry` | Decodes geometry the session does not tessellate ([External geometry](render-feed.md#external-geometry)) |
| `texture_decoder` | Decodes url textures for the feed, the 4.1 texture outputs and LoadSensor ([Texture decoding](render-feed.md#texture-decoding)) |

## X3DRC

Check `x3d_get_build_info` for `X3D_FEATURE_X3DRC` (`X3D_CPP_BUILD_X3DRC=ON`). These calls return
`X3D_ERR_UNSUPPORTED` in a build without the server. Use them between
calls on the session. Disconnect also works on a failed session. Calling from a tick returns `X3D_ERR_BUSY`.

| Function | Behavior |
|---|---|
| `x3d_session_x3drc_listen(session, policy_file, &port)` | Reads a [policy file](../../how-to/x3drc-write-a-policy.md) with at least one token and listens at `ws://127.0.0.1:<port>/x3drc` on a system-assigned port. Success replaces the previous listener and closes its clients. Failure zeros the port and preserves the old listener. Invalid arguments, unreadable or invalid policies give `X3D_ERR_ARGUMENT`. Listener startup failures give `X3D_ERR_IO`. |
| `x3d_session_x3drc_listen_text(session, policy_text, &port)` (minor 26) | The same with the policy itself, so a host that makes a token for this run need not write it to a file |
| `x3d_session_x3drc_disconnect(session)` | Closes all clients, discards outstanding remote work and joins the listener thread. Safe to repeat. Destroying the session also closes its listener. |

Keep ticking while clients await replies. Both tick calls service requests
and carry at most one queued submission into the same runtime tick as local
events. The I/O thread only handles transport. It never runs callbacks or
advances time. Timings cover the runtime phases. A fault during a submission
fails the session, as a failed local tick does: the runtime has no rollback.
`x3d_session_failure` names the submission, the tick and the exception.
Clients have already been told of the fault. Disconnect to release them before
replacing the session. See [ADR-0129](../../explanation/decisions/0129-x3drc-c-sessions.md).

## Fields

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

A field listener also accepts the ROUTE source name of an `inputOutput`
field. For example, registering for `translation_changed` on a Transform
reports `translation` to the callback. A declared field wins over an alias,
so an interpolator's `value_changed` keeps its name. Use the reflected names
for field lookup and reads.

Each listener receives the value the write delivered. A callback may read
fields, enqueue inputs for the following tick, and add or remove listeners. For each write, callbacks run in
registration order. Removing a listener takes effect immediately, and a
listener added during a callback starts with subsequent writes. A detached
binding stops sending notifications. Its registration can still be removed
by ID.

| Field call | Status |
|---|---|
| Unknown field | `X3D_ERR_NOT_FOUND` |
| Reading an inputOnly field, or listening to an inputOnly or initializeOnly one | `X3D_ERR_NOT_READABLE` |
| Setting a field that is not inputOutput, or posting to one that is neither inputOnly nor inputOutput | `X3D_ERR_NOT_WRITABLE` |
| A value with another type tag | `X3D_ERR_TYPE`, with a message such as "diffuseColor is SFColor, and the value is SFVec3f" |
| A node field | `X3D_ERR_UNSUPPORTED`; see [Editing a running scene](#editing-a-running-scene) |
| NULL or misaligned data, an SF count other than 1, a bool above 1, an unknown enum token | `X3D_ERR_ARGUMENT` |
| An image whose size overflows | `X3D_ERR_LIMIT` |
| Removing an unknown listener ID | `X3D_ERR_NOT_FOUND` |

## Node and field introspection

| Function | Behavior |
|---|---|
| `x3d_session_node_type` | The node's X3D type name. |
| `x3d_session_field_count`, `x3d_session_field_at` | The node's fields by index: reflected fields, then the fields a Script or shader declares. A PROTO instance lists `metadata` and the fields of its interface. |
| `x3d_session_find_field` | The description of one field by name. A PROTO instance also answers for the fields of the node its body begins with. |

`x3d_field_desc` gives the `name`, the `type` tag and the `access`
(`X3D_ACCESS_INITIALIZE_ONLY`, `_INPUT_ONLY`, `_OUTPUT_ONLY`,
`_INPUT_OUTPUT`). SFNode and MFNode fields report `X3D_SFNODE` and
`X3D_MFNODE`; walk them with `x3d_session_child_at` ([Editing a running
scene](#editing-a-running-scene)). A type
the C API cannot carry reports 0. Field and type names last until the session
is destroyed.

### Outline

A scene tree shows the part of the scene the user has opened. One call lists it (minor 15):

| Function | Behavior |
|---|---|
| `x3d_session_outline` | The root nodes, and below each node of `open` its children in every node field, depth first. Below an open Inline are the root nodes of its loaded scene, and below an open PROTO instance the children of the node its body begins with. A node placed twice has a row in each place. The children of a StaticGroup are left out, and nodes of `open` that have left the scene are ignored. At most `max_rows` rows, with `*truncated` set to 1 when there are more. |
| `x3d_outline_count`, `x3d_outline_at` | The rows: the `node`, its `type`, `def` and `proto_name`, the parent's `field` and the `index` in it, the `depth`, and whether it `has_children` or `enters_inline`. |
| `x3d_outline_free` | Frees the list and its strings. The node handles stay valid until the session is destroyed. |

To open the tree down to what the user clicked, pass the nodes of a [pick path](#selecting-placements) as
`open`.

## Editing a running scene

These calls walk and change the scene of a running session, with the
argument order and index rules of the [document edit calls](documents.md#editing-a-document)
([ADR-0126](../../explanation/decisions/0126-live-scene-edits-in-c.md)). A NULL
parent names the root nodes and ignores the field; an insert past the end, such
as at `SIZE_MAX`, appends.
Each call marshals one `RuntimeSession` edit (`childNodes`, `createNodes`,
`insertNode`, `removeNode`, `addRoute`, `removeRoute`, `editScene`).

| Function | Behavior |
|---|---|
| `x3d_session_child_count`, `x3d_session_child_at`, `x3d_session_children` | Nodes in a node field (an SFNode field holds zero or one), or the root nodes. `x3d_session_children` gives them all in one call; `x3d_session_child_at` reads the whole list each time. A PROTO instance answers for its interface fields. Unknown field: `ERR_NOT_FOUND`; a field that holds no nodes: `ERR_TYPE`. |
| `x3d_session_create_nodes` | Parses X3D text (XML, ClassicVRML or JSON; a whole document or a fragment of nodes) into new nodes outside the scene, under the load limits of the session's document (`ERR_LIMIT`) and within the scene's declared profile and components. Writes the root nodes' handles to `out` and their number to `*count`. More roots than `capacity`: `ERR_LIMIT`, nothing created. Text that does not parse, has no nodes or exceeds the profile: `ERR_PARSE`. |
| `x3d_session_create_diagnostics` (minor 20) | What the last `x3d_session_create_nodes` left out of its text, and nothing after one that failed: `X3D_DIAGNOSTIC_CATEGORY_READER` warnings for an unknown node or field, a bad value, an unknown USE or a missing PROTO declaration, and `X3D_DIAGNOSTIC_CATEGORY_ROUTE` errors for ROUTEs that do not bind. The rest of the text still became nodes. |
| `x3d_session_insert` | Puts a created node, or a node in the scene (then shared, DEF/USE), at an index of an inputOutput node field or of the roots. An empty field takes the child's containerField. Unknown field: `ERR_NOT_FOUND`; not a node field: `ERR_TYPE`; not inputOutput: `ERR_NOT_WRITABLE`; a full SFNode field, a child that contains the parent, a node type the field does not take (a Box in `children`), or a node the scene does not allow there (a second root placement, a StaticGroup boundary): `ERR_ARGUMENT`. |
| `x3d_session_remove` | Takes the node at an index out of a node field or the roots; `ERR_NOT_FOUND` when there is none. |
| `x3d_session_add_route`, `x3d_session_remove_route` | ROUTEs between nodes in the scene, with the rules of a document ROUTE: output to input of one type, `set_x` and `x_changed` naming inputOutput `x`, PROTO interfaces followed. Unknown field, or no such ROUTE to remove: `ERR_NOT_FOUND`; direction or type: `ERR_TYPE`. |
| `x3d_session_edit` (minor 21) | Makes a list of `x3d_scene_edit` as one change of the scene, or none of it: insert, move, remove, remove from every place, add or remove a ROUTE. A place is a parent and field, in front of a sibling (`before`) or at the end. Each edit is checked against the scene that the ones before it leave; ROUTEs are bound last. A node with several places needs `has_from` to say which one it leaves. A refused edit has the status of the single call, and its index goes to `*failed`. |
| `x3d_session_write` (minor 25) | The running scene as XML, ClassicVRML or JSON text that loads as the same scene, or one node of it with what is below it, the ROUTEs between those nodes and the PROTO declarations they use. See the rows on saving below. Longer than `max_bytes`: `ERR_LIMIT`. A node of a PROTO instance's body, or another encoding: `ERR_ARGUMENT`. |

| Rule | Behavior |
|---|---|
| Timing | An edit changes the scene when it is made. Transforms, bounds, sensors and the render feed follow at the next tick, whose delta lists the added and removed items. Values queued with `x3d_session_set_field` are delivered at that tick, after the edits. |
| The draw list | Children that come or go below one Group or Transform in a tick usually change only their own items. Edits below several parents in one tick, or a write to another node field, replace the draw list: the delta lists every item in `removed` and again in `added`, and [`replacement`](render-feed.md#changes-meshes-and-textures) is `X3D_REPLACEMENT_NODE_EDIT`. The meshes have new versions too, so the host reads everything again. To avoid that, tick and take a delta between the edits; a tick at an unchanged time will do. [Other causes](../subsystems/extract-deltas.md#replacement-reasons). |
| Refusals | A refused edit changes nothing. Any other failure inside an edit fails the session, as a failed tick does. |
| Created nodes | A created node's handle is `ERR_DETACHED` to every call but `x3d_session_insert` and `x3d_session_edit` until it is placed. One that is never placed is freed with the session. The text's PROTO instances, ROUTEs and Script or shader fields work in the session; its DEF and IMPORT names stay local to it. Its EXTERNPROTOs load as the scene's do, and one still pending is filled in after its nodes are placed; its Inlines load once placed. |
| Removal | A node left with no placement leaves the scene with its subtree: their handles report `ERR_DETACHED` and their ROUTEs are deleted. |
| Moves | A node that `x3d_session_edit` moves never leaves the scene: its clocks run on, a bound viewpoint stays bound, and its handle, ROUTEs and values last. |
| Documents | A session edit is not written to any `x3d_doc`. `x3d_session_write` gives the scene with its edits as text; load that and call `x3d_doc_write_with` for VRML97 or other urls. |
| What saved text has | Field values, nodes and ROUTEs as they are, whoever changed them, and the interface values of a PROTO instance. A Script's `initializeOnly` fields have the values the file gave them, not what its code assigned since. An Inline is its url, so what changed inside an Inline or a PROTO instance's body is not in the text. Comments and layout are lost. Each ROUTE the text cannot say is an `X3D_DIAGNOSTIC_CATEGORY_OMITTED` warning. |
| What starts again | Scripts, with the initial values of their `initializeOnly` and `inputOutput` fields as they stand, looping TimeSensors, followers, sequencers and physics. A node that a Script built in `initialize` is in the text, and the Script builds it again. |
| Names | A DEF name that two nodes share gets a number in the text (`Lamp_2`), and a nameless node that a ROUTE or a second place needs gets one from its type. |
| Callbacks | From a callback during a tick the calls are `ERR_BUSY`. |

## Interaction

[Let the user navigate and click](../../how-to/use-x3d-cpp-from-c.md#let-the-user-navigate-and-click) shows these calls in a program.

`x3d_session_options.interaction` selects what the session does with the
host's input. A call that needs a missing bit returns `X3D_ERR_UNSUPPORTED`.

| Bit | Behavior | Calls that need it |
|---|---|---|
| `X3D_INTERACTION_SENSORS` | Pointing-device, touch and key-device sensors | The KeySensor and StringSensor calls; `x3d_session_set_window_pointer`, `x3d_session_set_pointer` and `x3d_session_set_layer_rays` need any bit |
| `X3D_INTERACTION_ANCHORS` | A click follows an Anchor | |
| `X3D_INTERACTION_NAVIGATION` | NavigationInfo gestures move the viewer | The `x3d_session_nav_*` gestures, `x3d_session_set_nav_key`, `x3d_session_set_nav_mode`, `x3d_session_view_offset`, `x3d_session_set_view_offset` |
| `X3D_INTERACTION_ALL` | All three | |

The queries and viewpoint calls work on any session: without
`X3D_INTERACTION_NAVIGATION`, `x3d_session_navigation` reports `X3D_NAV_MODE_NONE`,
and without sensors or Anchors `x3d_session_pointer_target` reports no hit.
Input calls apply on the next tick. A host that moves the viewer itself, such
as a tracked room, leaves `X3D_INTERACTION_NAVIGATION` out.

| Function | Behavior |
|---|---|
| `x3d_session_set_window_pointer` | The pointer as a window reports it: pixels of the [`x3d_session_set_surface`](render-feed.md#render-feed) size from the top left, `present`, the primary `button` and the `modifiers`. The library works out the ray through the pixel with each layer's own camera as it stands, so a host that draws with the session's cameras needs neither of the next two calls (minor 33). |
| `x3d_session_set_pointer` | The pointer for the next tick: normalized screen position (x right, y up), the world ray through it, `present`, the primary `button` and the held `modifiers` (`X3D_MODIFIER_SHIFT`, `_CTRL`, `_ALT`). Pointing sensors pick with the ray; navigation drags with the screen position. Each change of `button` is queued with that call's position and each tick takes one change, so call it for every press and release as it happens. A non-finite position or ray component returns `X3D_ERR_ARGUMENT`. |
| `x3d_session_set_layer_rays` | In a LayerSet scene, one world ray and pick distance per layer for the same cursor position, set before `x3d_session_set_pointer`. Each layer has its own camera; without these the pointer's ray serves every layer. They stay until the next call; those that `x3d_session_set_window_pointer` works out go with that call. |
| `x3d_session_pointer_target` | What a press would hit now: the hit point, whether a pointing-device sensor, an Anchor or (for a sensor directly in an Anchor) both would activate, and the description of the sensor, else the Anchor's. It changes no pointer, hover or grab state. |
| `x3d_session_pick` | [Select placements](#selecting-placements) under the pointer, along a world ray or through a pixel of a view. Works without installed sensors and leaves pointer, hover and grab state unchanged. |
| `x3d_session_set_nav_key` | Holds or releases a navigation key (`X3D_NAV_KEY_FORWARD`, `_BACK`, `_LEFT`, `_RIGHT`). |
| `x3d_session_key_character`, `x3d_session_action_key`, `x3d_session_modifier_key` | KeySensor and StringSensor input: one well-formed UTF-8 character, a §21 Table 21.2 action key code (1–20), or a modifier (1 shift, 2 control, 3 alt). Other values return `X3D_ERR_ARGUMENT`. |
| `x3d_session_string_key` | StringSensor editing (§21.4.2): `X3D_STRING_KEY_TERMINATE` ends the string (`finalText`), `X3D_STRING_KEY_DELETE` removes the preceding character. |
| `x3d_session_nav_zoom`, `x3d_session_nav_pan`, `x3d_session_nav_move`, `x3d_session_nav_look` (minor 10) | Navigation gestures. See [Navigation](../subsystems/system-navigation.md#exposed-interface). |
| `x3d_session_nav_look_delta` | Turns the view right and up by radians in FLY and WALK, as a captured mouse does (minor 24). Calls before one tick add up, to at most a full turn per axis. |
| `x3d_session_advance_viewer` | Gives the viewer time beyond the scene's, before the next tick (minor 23). A paused host ticks at an unchanged time and passes the seconds that went by, so that [the user moves on](../subsystems/system-navigation.md#a-held-scene). Seconds that are negative or not finite are `X3D_ERR_ARGUMENT`. Works without any interaction bit. |
| `x3d_session_nav_view_all`, `x3d_session_nav_reset` | Frame the whole scene (§23.4.6), or return to the bound viewpoint. |
| `x3d_session_nav_view_object` | Goes to the object under the pointer in any mode, as a click does in LOOKAT, or frames the whole scene where the pointer is on none (minor 13). |
| `x3d_session_view_offset`, `x3d_session_set_view_offset` | Read the user's navigation offset from the bound viewpoint as of the last tick (column-major 4×4 in the viewpoint's frame; identity before the first tick), or replace it on the next tick. A host keeps the view across a reload of the same world by reading it and the bound viewpoint first, then binding that viewpoint and setting the offset, all before the new session's first tick. A transition between viewpoints runs through this offset: read meanwhile, it is the way still to go, and one set meanwhile is overwritten. A non-finite element is `X3D_ERR_ARGUMENT`. |
| `x3d_session_set_viewer_pose` | Places the active layer's camera from host tracking (`setViewerWorldPose`): a rigid column-major camera-to-world matrix that replaces the bound viewpoint, navigation offset and head pose across ticks and binds. NULL returns to the bound viewpoint. A matrix that is not finite and rigid is `X3D_ERR_ARGUMENT` and leaves the last pose. Works without any interaction bit. See [Input and view conventions](../native-host-contract.md#input-and-view-conventions). |
| `x3d_session_set_nav_mode` | Overrides `NavigationInfo.type`; `X3D_NAV_MODE_SCENE` restores it. |
| `x3d_session_nav_level` | Turns the view to the horizon, without pitch or roll, where the eye is and in the direction it faces (minor 18). |
| `x3d_session_set_nav_speed`, `x3d_session_set_nav_collision` | The user's factor on the scene's speed, and whether geometry stops the user in FLY and WALK (minor 13). They hold across binds, and `x3d_session_navigation` keeps giving the scene's speed. A factor that is not positive and finite is `X3D_ERR_ARGUMENT`. |
| `x3d_session_set_nav_orbit_scene` | Nonzero makes EXAMINE, EXPLORE and LOOKAT turn and zoom about the centre of the visible scene where the bound viewpoint's `centerOfRotation` is 0 0 0 (minor 36). Off by default. See [the orbit algorithm](../subsystems/system-navigation.md#examine-orbit-algorithm). |
| `x3d_session_navigation` | The mode the last tick used, the modes the bound NavigationInfo offers (bit `1 << mode`), `speed`, `avatar_size`, `visibility_limit`, the bound viewpoint's `near_distance` and `far_distance` (-1 when not authored) and its index in the viewpoint list. |
| `x3d_session_viewpoint_count`, `x3d_session_viewpoint_at` | The viewpoints of every layer in document order (`ctx.sceneViewpoints()`, see [extraction](../subsystems/extract.md)): node, description, type name, whether it is bound in the active layer, its DEF name and its authored pose in the world (both minor 18). Every viewpoint call reads the current scene, so an index always names the same viewpoint in all of them. The list is kept until the next call on the session that is not `const`, so reading it one viewpoint at a time costs one scene query. |
| `x3d_session_viewpoint_group_count`, `x3d_session_viewpoint_group_at` | The ViewpointGroups enclosing a viewpoint, outermost first (§23.4.7): node, description, `displayed`, `in_range` (size 0 0 0, or the last tick's viewer inside `center` ± `size`/2) and `retain_user_offsets`. A viewpoint is usable when every group is in range, and belongs in the list when it is usable and every group is displayed. |
| `x3d_session_bind_viewpoint` | Queues `set_bind` TRUE on a viewpoint by index. `X3D_ERR_ARGUMENT` when an enclosing ViewpointGroup is out of range. |
| `x3d_session_change_viewpoint` | Queues the first, last, next or previous usable viewpoint of a layer, as `Browser.changeViewpoint` does (minor 10). Steps queued for one tick add up. `X3D_ERR_NOT_FOUND` for a layer the scene lacks. |

An Anchor url that is a fragment binds that viewpoint in the runtime. Any
other url reaches `anchor_handler(user, activation, candidate)` during the
tick. The activation carries the complete authored url list, parameters, base
url and description, and `candidate` is the index of the url to decide.

| Return | Effect |
|---|---|
| `X3D_RESOURCE_STATUS_READY` | Accepts the url. The host loads it after the tick returns. |
| `X3D_RESOURCE_STATUS_PENDING` | Asks about the same url again on a later tick. |
| `X3D_RESOURCE_STATUS_FAILED` | Tries the next url, which may be a local fragment. |

The activation lasts for the callback. For a candidate X3D document, use `x3d_session_check_anchor_world` to compare
its profile and component requirements with the current session before accepting
it.

## Room and device input

A document loaded with `x3d_load_options.extensions` can hold the CAVE nodes
TrackedDeviceSensor, RoomFrameSensor and RoomGroup. Their coordinates,
lifecycle and validation are on
[Room and device input](../subsystems/room-and-device-input.md). Both calls
return `X3D_ERR_UNSUPPORTED` for a session whose document was loaded without
`extensions`.

| Function | Behavior |
|---|---|
| `x3d_session_submit_room_frame` | Copies one complete snapshot for the next ticks, replacing the last: a valid flag, the column-major `room_from_world` matrix, and an array of named devices, each with its own valid flag, room position (metres), axis-angle orientation (radians), buttons and joystick. Submit once per application frame before the tick. |
| `x3d_session_room_diagnostics` | An `x3d_diagnostics` list of what the last tick found wrong with the input or with RoomGroup placement (`CaveInputSystem::warnings`), as warnings in category `X3D_DIAGNOSTIC_CATEGORY_ROOM`. Empty for a scene without CAVE nodes. |

Set `struct_size` on the frame and on every device; it must be equal across the
device array, which the library steps by that size. A NULL or empty device
name, NULL buttons with a nonzero count, or a short struct is
`X3D_ERR_ARGUMENT` and keeps the previous snapshot. A bad matrix, pose or
joystick value is accepted and reported by the diagnostics after the tick.

## Selecting placements

`x3d_session_pick(session, view, query, hits, hit_size, capacity, &count)`
reports the nearest surface of each hit placement, ordered by world distance
from the ray origin. Ties follow scene traversal order. `view` is a
[registered view](views.md#multiple-views), whose eye settles LOD and Billboard
on the navigation layer, or `X3D_VIEW_NONE` for the tracked viewer.

| `x3d_pick_query.source` | Ray |
|---|---|
| `X3D_PICK_POINTER` (also a NULL query) | The current pointer's; zero hits while it is absent |
| `X3D_PICK_RAY` | `ray`: a finite world-space origin and a finite, nonzero direction |
| `X3D_PICK_PIXEL` | Through pixel (`x`, `y`) of the view, measured from its [lower left](views.md#multiple-views) |

```c
x3d_pick_hit nearest;
size_t count;
if (x3d_session_pick(session, X3D_VIEW_NONE, NULL, &nearest, sizeof nearest, 1,
                     &count) == X3D_OK && count) {
    /* nearest.shape identifies the node, nearest.item_id its placement. */
}
```

The function writes up to `capacity` entries `hit_size` bytes apart and reports the total in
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
`x3d_doc_child_at` in a matching document up to the Inline or PROTO instance.
The document API treats a PROTO instance as one node.

`x3d_session_item_path(session, id, &path, &count)` (minor 33) gives the same steps for an item of the
[draw list](render-feed.md), without a ray: which node, Inline or PROTO instance it belongs to. The
path of an item with a `render_target` starts at its RenderedTexture. When a node of the path has
left the scene or moved since the last extraction it returns `X3D_ERR_DETACHED`. It searches the
child lists on the way, so ask once for each added item.

Paths and their strings last until the next call that gives one, tick, edit or session
destruction. A pick keeps the last item path, and the other way round. Node handles remain allocated until session destruction
and report `X3D_ERR_DETACHED` after detachment.

## Related

- [C API](index.md), [Views and visibility](views.md) and [Render feed](render-feed.md)
- [Navigation](../subsystems/system-navigation.md) and [Pointing-device sensors](../subsystems/system-pointing.md)
