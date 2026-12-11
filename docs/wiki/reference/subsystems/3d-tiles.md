---
title: 3D Tiles
summary: "Load an explicit tileset and select X3D content for one or more perspective views."
tags: [reference, subsystem, geospatial, import]
updated: 2026-12-11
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

Here `host.place` attaches or draws one placement in the embedding application. Each content record owns an X3D scene, its resolved tile URI, the declaring tileset URI, the optional content group index in the declaring document, and column-major model-to-world matrices. A composite can yield several records with the same URI. Hosts replace their displayed set at each tick and release old selections when finished. See [ADR-0112](../../explanation/decisions/0112-3d-tiles.md).

## Resolver contract

| Boundary | Input | Result |
|---|---|---|
| Tile or external tileset | `AssetResolver(resolvedUri, AssetKind::Inline)`. Child URIs resolve against the document that declared them. Bytes determine the format. | Ready carries the complete file. Pending retries on a later tick. Failed produces a selection error. |
| Standalone glTF/GLB or an i3dm model URI | `InlineResolver({authoredModelUri}, sourceDirectory)` | The host returns a parsed X3D scene. For standalone content its asset cache can reuse the bytes it already supplied. |
| GLB inside b3dm, i3dm or cmpt | `InlineResolver({"data:model/gltf-binary;base64,..."}, containerDirectory)` | Decode the data URI in the host's model cache. A file-backed host can pass a cached GLB to the [mesh importer](asset-import.md). The SDK's stock mesh Inline resolver accepts local file paths. |

An Inline resolver signals asynchronous model loading by throwing `InlinePendingError`. A null scene reports failure. The host owns secondary glTF resources, path confinement, byte limits on transfers, and decoded model memory. Root parse errors throw. Errors for requested content appear in `Selection::errors`. A failed source retains its diagnostic while the branch remains active. A cache admission blocked by other resident content can retry when that content is released. `Selection::pending` indicates outstanding work. Calling `tick` with an empty view list releases resident selections and child documents.

## Selection and limits

Supply up to 16 eyes per tick. The optional clip matrix uses the same world-to-clip convention as `ViewDependentSystem::setViewVolumes`. The highest visible projected error determines refinement. For example, with a 1,000-pixel viewport, a 90-degree vertical field of view and 4 m of geometric error, the projected error at 100 m from the bound is 20 pixels. A threshold of 20 selects the parent at equality. ADD retains available ancestors. REPLACE switches when the visible children have coverage. Contentless tiles delegate to their children.

Spheres and orthogonal boxes use surface distance. Sheared or degenerate boxes use their world-axis enclosure for distance. WGS84 geographic regions use an enclosing ECEF box, transformed into the host frame. Longitude intervals may cross the antimeridian. Regions retain absolute ellipsoidal coordinates under a tile transform. Scale applies to geometric error and sphere radius. Transforms, origin subtraction and RTC placement use doubles. glTF +Y maps to tile +Z. Point cloud coordinates are already tile-local.

| Default limit | Value |
|---|---:|
| JSON document or table | 4 MiB |
| Encoded tile content | 64 MiB |
| Resident content budget | 256 MiB |
| Expanded tiles across documents | 65,536 |
| Tile nesting | 48, with a hard ceiling of 64 |
| Children, contents or direct composite members | 1,024 |
| Points per container, including composite members | 2,000,000 |
| Instances per container, including composite members | 100,000 |
| Request or materialization steps per tick | 16 |
| Outstanding pending resolver requests in active branches | 32 |

`Limits` configures these budgets. The resident charge includes source bytes, decoded point attributes, placement matrices, embedded model URIs awaiting resolution and external hierarchy records. It is a cache admission policy. Host-returned scene graphs, snapshots retained by callers and transient JSON parsing use additional memory. Polls favour the least recently requested source, with shallower tiles first on a tie. Unloading releases the controller’s pending request slots. The host owns cancellation of transfers it started.

## Content mapping

| Source | X3D representation |
|---|---|
| Explicit 1.0 or 1.1 tile | Inherited ADD/REPLACE, tile transform, tile/content bounds, viewer request volume, single or multiple contents, optional group index |
| b3dm | glTF scene with optional RTC_CENTER translation |
| i3dm | One shared model with a placement per instance, float or quantized positions, explicit or oct-encoded orientation, east/north/up and uniform or per-axis scales |
| pnts | Shape with PointSet, Coordinate, optional Normal and ColorRGBA. Supports float or quantized positions, float or oct-encoded normals, RGB, RGBA, RGB565 and constant RGBA |
| cmpt | Ordered nested tile contents with shared count and byte budgets |

Explicit tiling carries geometry and group membership. Implicit subtrees, batch table properties and IDs, structural metadata and EXT_mesh_features feature identities have no scene binding. The model resolver determines which glTF extensions it can decode. The built-in glTF importer accepts the Cesium tree sample's detailed model. Its billboard uses the unsupported required extension KHR_techniques_webgl. See the [OGC 3D Tiles standard](https://docs.ogc.org/cs/22-025r4/22-025r4.html).


## Sample and fuzz coverage

The `x3d_tiles` test uses generated tile containers and the repository’s glTF fixture. Set the CMake cache path `X3D_TILES_SAMPLE_DIR` to a local copy of the [Cesium sample tilesets](https://github.com/CesiumGS/3d-tiles-samples/tree/a30bfdf2d6cc55f4c3078e8aea3a793af6ebfd56) to include the discrete dragon LODs, city and point cloud, instanced trees, multiple contents, an ASCII glTF model and a composite assembled from the city samples. The `x3d_tiles_fuzz` target in the fuzz preset accepts either a manifest or a binary tile as input.
