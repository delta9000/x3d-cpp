---
title: "ADR-0112: Host-ticked 3D Tiles selection"
summary: A 3D Tiles tileset stays a streaming hierarchy next to the scene and supplies ordinary X3D scenes for the tiles in view.
tags: [adr, geospatial, import]
updated: 2026-12-25
related:
  - ../../reference/subsystems/3d-tiles.md
  - 0101-pending-inline-content.md
  - ../../reference/subsystems/geospatial.md
  - 0001-ext-firewall.md
---

# ADR-0112: Host-ticked 3D Tiles selection

## Status

Accepted

## Context

A tileset refines by screen-space error, may keep a parent while adding detail or
replace it with several children, and can refer to further tilesets that load later.

It could be imported as X3D LOD and Inline nodes, which would also export. LOD
ranges are fixed distances, though, so they lose the error measure when the window
changes size, and LOD has no rule for children that have not arrived.

## Decision

`Tileset` (`runtime/import/tiles/`, public in `x3d/tiles.hpp`) keeps the hierarchy.
The tiles it selects are ordinary X3D scenes with placement matrices. The host exports
them, draws them itself, or makes them children of a node in a running scene with
`ManagedChildren` (C: `x3d_session_show_tiles`), where lights, picking and collision
reach them.

**Selection.** Each tick the host gives the eye position, vertical field of view and
viewport height, and optionally the world-to-clip matrix.

- Without a matrix, a tile's error in pixels is its geometric error times the
  viewport height, divided by `2 D tan(FOV / 2)` for distance `D` to its bounds.
  With one, the projection's Y scale replaces the field of view.
- With several eyes, the largest error counts. An eye inside the bounds refines.
- A REPLACE tile stays until its visible children are ready. An ADD tile stays with
  them.

**Loading.** The host's asset resolver supplies tiles and nested tilesets, and its
Inline resolver supplies glTF models. A pending request is retried on a later tick
([ADR-0101](0101-pending-inline-content.md)). Requests, resident content and the
expanded hierarchy are all limited. When a branch leaves the view its requests are
dropped, and a bounded amount of its loaded content is kept for the view's return.

**Coordinates.** Transforms are combined in double precision. Boxes and spheres are
local to the tile, and regions are WGS84. glTF's Y-up is converted to the tile's
Z-up. GeoOrigin works as for other geospatial content.

**Metadata.** Tileset, tile and content properties become X3D MetadataSet nodes.
Those of one tile go on its placement Group, so tiles can share a model. Feature
tables become rows with typed columns, and feature IDs stay on the shape they
describe, so a pick can look up its row. Property textures are passed on as images
for the host to sample.

## Consequences

- Explicit and implicit tilesets follow the same selection and loading rules.
- The host samples feature and property textures.
- An export holds the tiles shown at that moment, not the streaming hierarchy.

## Alternatives rejected

- **A custom node that keeps the references in an X3D file.** Every reader would
  need its streaming rules.

## Related

- [3D Tiles](../../reference/subsystems/3d-tiles.md)
- [Geospatial](../../reference/subsystems/geospatial.md)
- [ADR-0001: Ext firewall](0001-ext-firewall.md)
