---
title: 3D Tiles
summary: "Load a tileset and select X3D content for one or more perspective views."
tags: [reference, subsystem, geospatial, import]
updated: 2026-12-29
related:
  - ../../explanation/decisions/0112-3d-tiles.md
  - geospatial.md
  - asset-import.md
---

# 3D Tiles

Include `x3d/tiles.hpp` and link `x3d_cpp::sdk`. Construct a `x3d::tiles::Tileset` from root document bytes, the document URI, an asset resolver and a model resolver. Pass a `geo::OriginFrame` to align tile placements with the containing X3D world. The default frame uses geocentric metres. See [Geospatial](geospatial.md).

```cpp
x3d::tiles::Tileset tiles(rootBytes, rootUri, assetResolver, modelResolver, {}, origin);
x3d::tiles::View view{eyeInWorld, verticalFovRadians, viewportHeightPixels, worldToClip};
auto selected = tiles.tick(std::span(&view, 1), 16.0);
for (const auto &content : selected.contents) {
  for (const auto &modelToWorld : content->placements)
    host.place(content->scene, modelToWorld);
}
```

Here `host.place` attaches or draws one placement in the embedding application. Each content record owns an X3D scene, its resolved tile URI, the declaring tileset URI, the optional content group index in the declaring document, and column-major model-to-world matrices. A composite can yield several records with the same URI. Hosts replace their displayed set at each tick and release old selections when finished. `tiles::documentOf(*content->scene)` returns an independent `X3DDocument` for a session of its own: cloned nodes with sharing kept, DEF names, base URLs and scene-level ROUTEs, without PROTO declarations, Inline loader state or the tileset's resolvers. See [ADR-0112](../../explanation/decisions/0112-3d-tiles.md).

To make the tiles part of a running scene, give their nodes to a grouping node of it. `x3d::runtime::ManagedChildren` in `x3d/session.hpp` adds and removes what changed between two calls, and `placedDocumentOf` returns a content's graph under a Transform per placement:

```cpp
std::vector<x3d::runtime::ManagedChildren::Entry> entries;
for (const auto &content : selected.contents)
  entries.push_back({content, [&content] { return x3d::tiles::placedDocumentOf(*content); }});
shown.show(session, *group, entries); // a ManagedChildren kept for this group
```

`tiles::frameOf(rootBytes)` gives an origin frame for a tileset shown by itself, and the centre and radius of its root volume in the X3D world ([rule](../c-api/tiles.md#tiles-in-a-running-scene)). Placements become single-precision Transforms, so use it, or an origin near the tiles, for an earth-fixed tileset.

## From C and Python

The [C API](../c-api/tiles.md) exposes the same controller through
`x3d_tileset_create` and `x3d_tileset_tick`. The asset handler supplies
original tile bytes. Model urls go to the optional Inline handler, or to
the asset handler without one. The adapter imports glTF itself, embedded
GLBs included, through `assetResolversWithGltf`
([Asset import](asset-import.md#inline-and-inlinegeometry-urls)). Both
handlers use the resource callback's ready, pending and failed responses. In C++, an
[`AssetResult::finalUrl`](system-asset-io.md) moves the base of a redirected tileset
or tile to where it was found. Each `x3d_tile_selection_document`
call gives the host a new document for the selected content, from `tiles::documentOf`.

In the browser, `examples/web/web/x3d-tiles.js` drives the same calls from the
bound camera and draws each selected content with the WebGPU renderer
([Browser viewer](../examples/web.md#3d-tiles)).

In the [Python binding](python-c-api.md), `resolve_asset` and
`resolve_model` take a resolved URL and resource kind and return bytes,
`x3d_c.PENDING` or `None`. This example reads one selection per host frame.

```python
from x3d_c import Library, OriginFrame, TileLimits, TileView

with Library().load_tileset(root_bytes, root_uri, resolver=resolve_asset,
                            inline_resolver=resolve_model, limits=TileLimits(requests_per_tick=8),
                            origin=OriginFrame((6378137, 0, 0))) as tiles:
    for eye in eyes_by_frame:
        with tiles.tick([TileView(eye, 0.785398, 1080)], 16) as selected:
            for message in selected.errors:
                print(message)
            for content in selected.contents:
                with content.open_scene() as scene:
                    items = scene.snapshot().added
                    for matrix in content.placements:
                        host.draw(scene, items, matrix)
```

Keep ticking while `selected.pending` is true. A selection survives later
ticks and tileset closure. Open scenes before closing their selection.
Each scene is an independent session. For a point with an explicit batch
ID, find the `3DTiles` entry in `scene.item_metadata(item)`, then read
`batch = entry["batch"]` and `feature_id = batch["featureIds"].value[point]`.
`batch["propertyTable"].feature_properties(feature_id)` gives the row.
For example, `row["height"].value` is a tuple of typed field elements.

## Resolver contract

| Boundary | Input | Result |
|---|---|---|
| Tile, external tileset, subtree, external subtree buffer or metadata schema | `AssetResolver(resolvedUri, AssetKind::Inline)`. Content and subtree URI templates resolve against the declaring tileset. External subtree buffers resolve against the subtree URI. A schema URI resolves against the declaring tileset. Bytes determine the format. | Ready carries the complete file. Pending retries on a later tick. Failed produces a selection error. |
| Standalone glTF/GLB or an i3dm model URI | `InlineResolver({authoredModelUri}, sourceDirectory)` | The host returns a parsed X3D scene. Splat tilesets hold their splats here, [SPZ-compressed](extract-splats.md#capture-files) or not. For standalone content its asset cache can reuse the bytes it already supplied. |
| GLB inside b3dm, i3dm or cmpt | `InlineResolver({"data:model/gltf-binary;base64,..."}, containerDirectory)` | Decode the data URI and import the GLB. `importer::assetResolversWithGltf` does both in memory; `meshInlineResolver` reads only local files. |

A resolver must not tick, assign to or destroy its own tileset: a nested `tick` throws
`std::logic_error` and changes nothing. The host owns secondary glTF resources, path confinement,
byte limits on transfers and decoded model memory.

| Event | Result |
|---|---|
| An Inline resolver throws `InlinePendingError` | The model is still loading |
| It returns a null scene | Failure |
| The root document does not parse | Throws |
| Requested content fails, also by exceeding a parse limit in its nested document | An entry in `Selection::errors`. A failed source keeps its diagnostic while the branch remains active |
| `OperationCancelled`, or a limit exceeded while the host has a parse meter active | Ends the tick |
| Other resident content leaves no room for it | It is fetched again once the room it needs is free and the other loads have finished |

`Selection::pending` indicates outstanding work. Calling `tick` with an empty view list releases all
loaded content and child documents.

## Selection and limits

### Views

Supply up to 16 eyes per tick. The optional clip matrix uses the same world-to-clip convention as
`RuntimeSession::setViews`. Set `view.depth` to `x3d::runtime::ClipDepth::ZeroToOne` for unsigned
clip Z (Python `TileView(..., zero_to_one=True)`). Both depth ranges support reverse Z and infinite
far.

With a matrix, the focal length in pixels is the projection's Y scale times half the viewport
height. The selector removes the component of the spatial Y row parallel to the W row, which
isolates this scale even on a rotated asymmetric wall. Without a matrix it uses `verticalFov`.

### Refinement

The highest visible projected error decides whether a tile refines. For example, with a 1,000-pixel
viewport, a 90-degree vertical field of view and 4 m of geometric error, the projected error at
100 m from the bound is 20 pixels. A threshold of 20 selects the parent at equality.

| Tile | Rule |
|---|---|
| ADD | Keeps available ancestors |
| REPLACE | Switches when the visible children have coverage. When the view moves away from a tile whose own content is not loaded, its loaded descendants stay selected until it is |
| Without content | Refines by its error too, so a distant branch of a large tileset is not loaded. It refines whatever its error when that error is 0, or when it stands in for the content of a refined REPLACE tile |

### Distance and error

Projected error uses the shortest distance in metres from the eye to the tile volume. Distance is zero inside or on the boundary. A viewer request volume admits an eye at zero distance. The controller tests each clip plane against the farthest point of the volume along the plane normal.

| Volume | Distance and transforms |
|---|---|
| Box | The transformed half axes define a parallelepiped. Shear and collapse to a plane, line or point are supported. |
| Sphere | Non-uniform scale or shear can turn the sphere into an ellipsoid. A singular transform can collapse it to a disk, segment or point. |
| Region | Longitude and latitude in radians and ellipsoidal heights in metres bound a WGS84 solid. Longitude may cross the antimeridian. The minimum supported height is −6,300,000 m. Tile transforms leave the region in absolute geodetic coordinates. |

The maximum stretch of the cumulative tile transform scales geometric error. This factor is the largest singular value of the transform’s linear part. Transforms, origin subtraction and RTC placement use doubles. glTF +Y maps to tile +Z. Point cloud coordinates are already tile-local.

| Default limit | Value |
|---|---:|
| JSON document or table | 16 MiB |
| Encoded tile content | 64 MiB |
| Resident content budget | 256 MiB |
| Expanded tiles across documents | 1,048,576 |
| Tile nesting | 48, with a hard ceiling of 64 |
| Children, contents or direct composite members | 1,024 |
| Points per container, including composite members | 2,000,000 |
| Instances per container, including composite members | 100,000 |
| Request or materialization steps per tick | 16 |
| Outstanding pending resolver requests in active branches | 32 |
| Bits per subtree availability stream | 8,388,608 |
| Metadata budget per document or composite | 1,048,576 units across nodes, field elements and text bytes, including table cells that hold `noData`. Feature IDs per vertex, point or instance cost bytes alone |

`Limits` configures these budgets.

### Resident content

The resident budget decides what the cache admits. Host-returned scene graphs, snapshots kept by
callers and transient JSON parsing use additional memory. It counts:

- source bytes, decoded point attributes and placement matrices;
- embedded model URIs awaiting resolution and external hierarchy records;
- each content record with its URIs, and failure diagnostics;
- the root document's content records and metadata, so a root that names more contents than the
  budget holds is refused.

Content that leaves the selection stays loaded, up to a quarter of the budget, so a view that
returns fetches nothing. The least recently selected goes first, and all of it goes when content in
view needs the room.

Polls favour the least recently requested source, with shallower tiles first on a tie. A request
that leaves the selection gives up its slot. The host cancels the transfers it started.

## Content mapping

| Source | X3D representation |
|---|---|
| Explicit 1.0 or 1.1 tile | Inherited ADD/REPLACE, tile transform, tile/content bounds, viewer request volume, single or multiple contents, optional group index |
| b3dm | glTF scene with optional RTC_CENTER translation |
| i3dm | One shared model with a placement per instance, float or quantized positions, explicit or oct-encoded orientation, east/north/up and uniform or per-axis scales |
| pnts | Shape with PointSet, Coordinate, optional Normal and ColorRGBA. Supports float or quantized positions, float or oct-encoded normals, RGB, RGBA, RGB565 and constant RGBA |
| cmpt | Ordered nested tile contents with shared count and byte budgets |

The reader accepts these departures from the 3D Tiles schema, which published tilesets contain:

| Property | Reading |
|---|---|
| Missing `geometricError` | A tile takes its parent's error, and a root tile the tileset's, or 0. |
| `content` or `transform` set to null | Absent. |
| Content `boundingVolume` without a box, region or sphere | Absent, so the tile's own volume applies. |
| `asset.gltfUpAxis` from before 1.0 | X, Y or Z in either case turns the models of that document. Point clouds keep their coordinates. |
| `3DTILES_content_gltf` in `extensionsRequired` | Accepted. The other extensions accepted there are `3DTILES_metadata` and `3DTILES_batch_table_hierarchy`. |

## Implicit tiling

A quadtree splits the first two box axes or the longitude and latitude of a region. An octree also splits the third axis or ellipsoidal height. Each level halves the geometric error. The controller reads one subtree when traversal reaches its root. It accepts JSON and version 1 binary `.subtree` files with little-endian chunk lengths. Buffers can reside in the binary chunk, a base64 data URI or a separate asset.

Within a subtree, tile and content availability use level order, then Morton order with x in the least significant bit, followed by y and optionally z. Child-subtree availability uses Morton order at the boundary. Each content template has its own availability. Constants apply across the stream. A bitstream stores its first entry in bit zero of byte zero. Global `{level}`, `{x}`, `{y}` and octree `{z}` coordinates expand in both kinds of template. The expanded URI limit is 16,384 bytes. `availableLevels` counts the root as level one of the hierarchy. Its template coordinate is zero.

## Metadata and feature picking

Selected model scenes carry tile-level metadata on a wrapping Group. A pnts Shape carries it directly. The metadata field holds a `MetadataSet` named `3DTiles`. The Group shares the model's child nodes, so two contents using one cached model can carry different tile metadata. The host model resolver supplies the metadata on model Shapes. The built-in glTF importer supplies the binding below.

| Named set or field | Meaning |
|---|---|
| `tileset`, `tile`, `group`, `content` | Each entity set uses its class ID as its X3D `reference`. Children have the authored property names. 1.1 entities and `3DTILES_metadata` entities use the same binding. Implicit tile and content entities use the row corresponding to their rank among available entries. |
| `batch` on the tile Group or pnts Shape | `propertyTable.value[id]` holds a legacy batch row. A pnts point or i3dm placement uses `featureIds.value[index]` when present and its own index otherwise. For b3dm, the model Shape supplies the IDs from `_BATCHID` or `BATCHID`. Float IDs round to the nearest whole number when within 0.25 of it (Draco quantizes them); a JSON batch column whose length is not `BATCH_LENGTH` is dropped and the rest of the row kept. |
| `meshFeatures` on a glTF Shape | A feature set uses its authored label or `featureId_N`, where N is the set index. The set's `featureIds` is a MetadataInteger indexed by primitive vertex for attribute and implicit IDs. A null ID maps to −1. On a skinned Shape with shared coordinates, subtract its `vertexOffset` when present. |
| `propertyTable` in a feature set | A shared MetadataSet containing row sets in feature-ID order. Its `reference` names the class. `meshFeatures.propertyTables` also lists the tables in document order. The legacy glTF feature set is named `batch`. |
| `texture` in a texture feature set | `texCoords` holds source UV pairs in glTF convention, `channels` lists image components least significant byte first, and `wrap` gives the glTF S and T modes when a sampler is present. An authored `KHR_texture_transform` set supplies the UV transform. The host samples `imageUri` or the image file bytes in `encodedImage` and compares the ID with the set's optional `nullFeatureId`. |
| `propertyTexture_N` on `meshFeatures` | N is the document property texture index. Each property has the same image, channel and UV fields as a feature texture. Its `schema` describes the texel value. `filter` gives the sampler’s minification and magnification modes when present. Property-level `offset` and `scale` override the schema values. Enum properties include the `enum` definition. |
| `propertyAttribute_N` on `meshFeatures` | N is the document property attribute index. Pass the primitive-local vertex index to `featureProperties` to read that vertex’s typed row. |

For a vertex pick, read the integer at the picked vertex in the feature set, then call `x3d::tiles::featureProperties(*table, id)`. This returns the row MetadataSet or a null pointer for an out-of-range ID. Each child is a typed MetadataBoolean, MetadataInteger, MetadataDouble, MetadataString or nested MetadataSet. Vector, matrix and array values occupy successive field elements. Binary 64-bit integers use decimal strings to preserve their precision. Structural tables support boolean bits, string and array offsets, enums, normalization, scale, offset, no-data values and defaults.

JSON entities use the class default for an absent property or a stored value equal to `noData`. A missing value without a default has no child node. Numeric transforms apply normalization, then scale, then offset. Defaults already have their final values. A legacy hierarchy row names its class in `reference` and inherits from parents in declared order. A batch column takes precedence over a class property, and an instance’s own class takes precedence over its ancestors. The host samples property textures in glTF UV space and uses the listed channels and schema to interpret the raw texel bytes.

Subtree properties with bounding-volume or geometric-error semantics are available on the entity set. Selection uses the bounds and errors derived from the implicit root. See the [OGC 3D Tiles standard](https://docs.ogc.org/cs/22-025r4/22-025r4.html).

The built-in glTF importer reads the Cesium tree sample’s detailed model. Its billboard requires the unsupported KHR_techniques_webgl extension.

## Sample and fuzz coverage

| Test | Covers |
|---|---|
| `x3d_tiles` suite | The CC0 Cesium four-row property table and property texture, a Khronos triangle with sparse and implicit feature IDs and a sparse property attribute, JSON schema defaults and legacy batch inheritance |
| Sample tests | The [pinned Cesium sample tilesets](https://github.com/CesiumGS/3d-tiles-samples/tree/a30bfdf2d6cc55f4c3078e8aea3a793af6ebfd56): explicit tile selection, legacy containers, both sparse implicit hierarchies and several metadata granularities, including the point cloud's per-vertex classification and intensity |
| `x3d_tiles_fuzz` | Manifest JSON, subtree JSON, binary subtrees and legacy containers |
| `runtime/import/tiles/tests/tileset_fuzz.cpp` | `Tileset::tick` with a host that answers any file, late, never or redirected, and imports the models |

For the sample tests, set `X3D_TILES_SAMPLE_DIR` to a local Cesium sample checkout or enable
`X3D_CPP_FETCH_TILES_SAMPLES` to fetch the pinned files. The full preset enables the fetch.
