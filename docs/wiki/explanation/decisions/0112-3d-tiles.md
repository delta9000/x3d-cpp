---
title: "ADR-0112: Host-ticked 3D Tiles selection"
summary: "Keep the tile hierarchy alongside the X3D scenes that supply its drawable content."
tags: [adr, geospatial, import]
updated: 2026-12-11
related:
  - ../../reference/subsystems/geospatial.md
  - 0101-pending-inline-content.md
  - 0001-ext-firewall.md
---

# ADR-0112: Host-ticked 3D Tiles selection

## Status

Accepted

## Context

An X3D LOD selects one child by distance. A tileset can add detail while retaining its parent, replace a parent with several children, and refer to another tileset whose hierarchy arrives later. A static import could use Transform or GeoLocation for placement, Inline for each URL and LOD for replacement. That tree can be authored and exported in standard X3D. Its distance ranges lose the geometric error when a host resizes a viewport. Its LOD children also lack the readiness and unload policy needed for an asynchronous replacement.

## Decision

Keep the hierarchy in a C++ `Tileset` controller under `runtime/import/tiles/`. Expose it through `x3d/tiles.hpp`. Its selected content consists of ordinary X3D scenes and placement matrices. A host can attach the scenes to its world or export the displayed placements. A snapshot loses refinement policy, unloaded content and external tileset boundaries. An `extras.x3d` node could preserve those references in an X3D file, but every reader would then need its streaming semantics.

On each tick the host supplies the eye position, vertical perspective field of view (radians), viewport height (pixels) and optionally the world-to-clip matrix it also gives to `ViewDependentSystem::setViewVolumes`. For multiple eyes select against the largest visible error. With a clip matrix, multiply geometric error by the projection Y scale and half the viewport height, then divide by distance to the tile bound. Without a matrix, for distance D to the tile bound, projected error in pixels is geometric error in world metres times viewport height divided by (2 D tan(FOV/2)). Positive error inside the bound requests refinement. Equality keeps the parent. Traverse children in document order. REPLACE keeps available ancestor content until all visible replacement branches have coverage. ADD keeps available parent content alongside ready descendants.

The host initiates I/O across the boundary in [ADR-0001](0001-ext-firewall.md). Resolve tile bytes and external tilesets through the asset resolver, and accept glTF model scenes from the host's Inline resolver. Standalone models retain their URI. Embedded GLBs reach the model resolver as data URIs. A file-backed host can use the existing glTF importer on its model cache. A pending response is eligible again on a later tick. Bound resolver calls per tick, outstanding pending requests, resident content and the expanded hierarchy. Release requests when the view leaves a branch, and keep a bounded amount of its loaded content for the view's return. Selection depends only on the inputs and resolver responses at successive host ticks. See [ADR-0101](0101-pending-inline-content.md).

Compose column-major transforms as parent times child in double precision. Boxes and spheres are tile-local. Regions are WGS84 longitude/latitude radians and ellipsoidal heights in metres, independent of tile transforms. Apply RTC_CENTER in tile coordinates and convert glTF Y-up to tile Z-up before tile placement. Use the same GeoOrigin subtraction and optional east/up/south rotation as other X3D geospatial content. See [Geospatial](../../reference/subsystems/geospatial.md).

Expand each requested implicit subtree into the same tile records traversed by the controller. Subtree availability controls which records and content URIs exist. A child subtree occupies a request slot when its branch becomes visible. Keep template coordinates in the declaring tileset's grid across subtree boundaries.

Bind tileset, tile, content and group properties to named X3D MetadataSets on the selected tile Group or point Shape. A model resolver may share a scene across tiles. Put tile-specific properties on a placement Group so that model reuse preserves the properties of each placement. Bind legacy batch and structural property tables as indexed row sets with typed property children. Store feature IDs on the primitive Shape, point Shape or placement Group that owns their indexing domain. A picker can resolve an ID to a row without changing the renderer or inferring a property from a triangle number.

Resolve JSON defaults and inherited batch properties on their entity or feature row. Bind property attributes as vertex-indexed rows. Preserve property textures as an image source with glTF UVs, channels, sampler state and schema so the host can sample properties across the primitive surface.

## Consequences

Explicit and implicit hierarchies use the same screen-space error, pending fallback and unload rules. Selected X3D graphs carry ordinary metadata nodes that hosts can inspect or serialize with the displayed geometry. The host owns selection lifetime, scene attachment and texture sampling for feature IDs and texel properties.
