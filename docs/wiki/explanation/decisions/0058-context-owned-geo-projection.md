---
title: "ADR-0058: Context-Owned Immutable Geospatial Projection"
summary: "Each execution context keeps one fixed geospatial projection, so worlds cannot change each other's conversions."
tags: [adr, geospatial, ownership, runtime]
updated: 2026-12-23
related:
  - 0053-geo-projection-seam.md
  - ../../reference/subsystems/geospatial.md
  - ../../reference/subsystems/activation-ownership.md
  - 0057-scene-owned-author-fields.md
---

# ADR-0058: Context-Owned Immutable Geospatial Projection

## Status

Accepted. Supersedes the process-wide setting of [ADR-0053](0053-geo-projection-seam.md).

## Context

The projection was a global setting, read whenever a conversion did not name one.
Creating a second world with another projection changed the first world's camera and
meshes while its cached transforms kept the old values. It could also free a
projection the first world still used.

## Decision

- `X3DExecutionContext` receives a `shared_ptr<const geo::GeoProjection>` when it is
  created and keeps it for life. `SessionOptions::geoProjection` supplies it, and
  null means the built-in one. There is no setter.
- Every function that converts coordinates takes the projection as an argument, so
  forgetting it is a compile error.
- To use another projection, create a new session.

## Consequences

- No cache has to be cleared for a changed projection.
- A host projection shared by worlds on several threads must do its own locking.

## Related

- [Geospatial](../../reference/subsystems/geospatial.md)
- [Activation and ownership](../../reference/subsystems/activation-ownership.md)
- [ADR-0057: Scene-owned author fields](0057-scene-owned-author-fields.md)
