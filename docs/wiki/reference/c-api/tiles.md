---
title: "C API: 3D Tiles"
summary: "Stream an OGC 3D Tiles tileset through the C ABI, select content for host views, and read tile metadata and feature properties."
tags: [reference, c-api, sdk, 3d-tiles]
updated: 2026-12-25
related:
  - index.md
  - ../subsystems/3d-tiles.md
---

# C API: 3D Tiles

`x3d_tileset_create(json, size, document_uri, &options, &tileset)` takes the
exact root JSON byte count and a nonempty URI for resolving relative paths.
Zero-initialize `x3d_tileset_options` and set `struct_size` to its size in
bytes. `asset_handler` is required. A redirected tileset, subtree, buffer or
content file reports where it came from with
[`x3d_resource_reply_url`](documents.md#resource-handler). Malformed root JSON returns
`X3D_ERR_PARSE`. A root larger than `json_bytes` returns `X3D_ERR_LIMIT`, and
a missing `asset_handler` `X3D_ERR_ARGUMENT`.

| Option | Meaning |
|---|---|
| `asset_handler`, `asset_user` | Required resource handler for original tile, subtree, buffer and schema bytes. Requests use `X3D_RESOURCE_KIND_INLINE`. |
| `inline_handler`, `inline_user` | Optional resource handler for model urls; without it the asset handler answers them. The adapter imports glTF and GLB bytes itself and decodes embedded GLB data URIs without a request ([Asset import](../subsystems/asset-import.md#inline-and-inlinegeometry-urls)). Any other model is parsed as an X3D document, whose nested references load through the same handler. |
| `origin`, `basis` | Three geocentric coordinates in metres and an optional pointer to nine doubles giving the east, up and south vectors in order. With NULL basis, placements use origin subtraction alone. |
| `json_bytes`, `content_bytes`, `resident_bytes`, `tiles`, `depth`, `children`, `instances`, `points`, `requests_per_tick`, `in_flight_requests`, `subtree_bits`, `metadata_values` | Zero and omitted trailing fields keep the [controller defaults](../subsystems/3d-tiles.md#selection-and-limits). |

`x3d_tileset_tick(tileset, views, count, maximum_error_pixels, &selection)`
accepts up to 16 `x3d_tile_view` records. Set each `struct_size` to the
array stride in bytes, including at least `height_pixels`. Supply a
world-space `eye` and positive `height_pixels`. A `world_to_clip` pointer to 16
column-major floats supplies both frustum and focal scale. Set `clip_depth`
to `X3D_CLIP_GL` (zero or omitted) or `X3D_CLIP_ZERO_TO_ONE`. Without a
matrix, supply `vertical_fov` in radians between zero and π. The error threshold
must be nonnegative. All numbers must be finite. The largest visible error
governs refinement. Zero views releases all loaded content and permits NULL.

| Function | Result |
|---|---|
| `x3d_tile_selection_pending` | A nonzero flag means more work is outstanding. A pending request leaves the tick successful and can coexist with drawable content. Tick again to retry. One tick fetches a content's bytes and a later one converts them, so even a handler that answers `X3D_RESOURCE_STATUS_READY` at once needs more than one tick. |
| `x3d_tile_selection_error_count`, `x3d_tile_selection_error_at` | Content errors as borrowed strings, one per index. |
| `x3d_tile_selection_count`, `x3d_tile_selection_at` | Each `x3d_tile_content` gives the declaring `tileset_uri`, resolved `uri`, `group` when `has_group` is set, and `placement_count`. |
| `x3d_tile_selection_placement_at` | Copies the indexed placement into 16 column-major doubles mapping model coordinates to X3D world coordinates. |
| `x3d_tile_selection_document` | Copies the displayed graph, DEF bindings and scene-level ROUTEs into an independent `x3d_doc`. The copy omits PROTO declarations, Inline loader state and the controller callbacks. Pass a resource handler when creating a session that needs further resources. The host applies each placement separately. |
| `x3d_tile_selection_free`, `x3d_tileset_destroy` | Release one selection or the controller. |

## Tiles in a running scene

| Function | Result |
|---|---|
| `x3d_tileset_frame_of` (minor 14) | Where to put a tileset shown by itself, from its root JSON: `origin` and `basis` for the options, and the `center` and `radius` of the root's bounding volume in the X3D world, for a first Viewpoint. A root more than 1,000 km from the earth's centre counts as earth-fixed. Its origin is its transform's translation, or the centre of its volume where the transform has none, with east, up and south as +X, +Y and +Z. Any other root keeps its origin and its +Z becomes +Y. |
| `x3d_session_show_tiles` (minor 14) | Makes the children of a grouping node hold the selected contents at their placements. Call it after each `x3d_tileset_tick`. Content the last call showed keeps its nodes, new content is added and the rest removed. Children the host or the scene put there stay. A NULL selection removes the tiles. |

Shown this way, the contents share the scene's lights, picking, collision,
navigation and render feed. The alternative is a session per content, from
`x3d_tile_selection_document`, which the host places and draws itself.

## Metadata

For a picked render item, `x3d_session_item_metadata_count` and
`x3d_session_item_metadata_at` enumerate metadata along its path, outermost
first. Use `x3d_session_metadata_count` and `x3d_session_metadata_at` to
enumerate a MetadataSet's children. Read `name`, `reference` and leaf
`value` with `x3d_session_get_field`. Given a property table node and a
[resolved feature ID](../subsystems/3d-tiles.md#metadata-and-feature-picking),
`x3d_session_feature_properties` returns the row MetadataSet. An absent row
returns `X3D_ERR_NOT_FOUND`. A table of the wrong node type returns
`X3D_ERR_TYPE`.

## Related

- [C API](index.md)
- [3D Tiles](../subsystems/3d-tiles.md)
