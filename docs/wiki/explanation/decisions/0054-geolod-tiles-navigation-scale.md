---
title: "ADR-0054: GeoLOD Tiles and GeoViewpoint Navigation Scale"
summary: GeoLOD tiles load and unload like Inlines, and GeoViewpoint scales avatar size and visibility with elevation.
tags: [adr, geospatial, inline, navigation]
updated: 2026-12-23
related:
  - 0070-deferred-inline-loader-ancestry.md
  - 0051-runtime-inline-expansion.md
  - ../../reference/subsystems/geospatial.md
---

# ADR-0054: GeoLOD Tiles and GeoViewpoint Navigation Scale

## Status

Accepted

## Context

GeoLOD (§25.3.4) names tiles by url and replaces a tile with its children as the
viewer approaches. GeoViewpoint (§25.3.11) scales navigation with elevation. It
gives a formula for speed and asks for "an appropriate value" for avatar size and
visibility limit.

## Decision

**GeoLOD** uses the resolver of [ADR-0051](0051-runtime-inline-expansion.md).

- Child tiles are requested in range and shown once all of them have loaded. Until
  then the root tile stays.
- Out of range, the children are released.
- `children` reports the tiles that are shown. There is no hysteresis, since the
  clause has none.
- Without `rootNode` and `rootUrl`, nothing is shown out of range. Authored `rootNode`
  content stays attached while tiles are shown, like a hidden LOD level.
- A tile that names a document it is part of is refused with a `Cycle` warning, as for
  an Inline ([ADR-0070](0070-deferred-inline-loader-ancestry.md)).

**GeoViewpoint** multiplies `avatarSize` and `visibilityLimit` by
`max(1, elevation / 10)`.

- They never fall below the authored values, because `avatarSize` also sets the
  collision distance and the near plane.
- A `visibilityLimit` of 0 stays unlimited.
- The authored values are kept as the base, so scaling does not accumulate and
  binding another viewpoint restores them.

## Consequences

- Tile refinement never leaves a hole while tiles load.
- Without a NavigationInfo, nothing is hidden by distance.

## Related

- [Geospatial](../../reference/subsystems/geospatial.md)
