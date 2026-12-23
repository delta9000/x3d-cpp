---
title: "ADR-0046: LoadSensor as a System over the AssetResolver Seam"
summary: "A runtime System drives LoadSensor through the host's AssetResolver, asking for each url at most once per tick."
tags: [adr, loadsensor, networking, asset-resolver, events, conformance]
updated: 2026-12-23
related:
  - 0051-runtime-inline-expansion.md
  - 0023-assetresolver-second-backend-swap-test.md
  - 0038-local-resolver-path-confinement.md
  - ../../reference/subsystems/system-loadsensor.md
  - ../../reference/subsystems/system-asset-io.md
  - 0045-shared-mesh-instancing.md
---

# ADR-0046: LoadSensor as a System over the AssetResolver Seam

## Status

Accepted. Inline children that load at run time are covered by
[ADR-0051](0051-runtime-inline-expansion.md).

## Context

LoadSensor (§9.4.3) reports whether its children have loaded. That needs an answer,
every tick, to whether a url is available. `AssetResolver`
([ADR-0023](0023-assetresolver-second-backend-swap-test.md)) already gives one:
ready, pending or failed.

## Decision

`LoadSensorSystem` keeps the state of each sensor outside the node and sends its
events through the normal cascade.

- **What counts as loaded.** An Inline expanded while parsing is loaded. Any other
  child is asked for through the resolver.
- **No I/O by default.** Without a resolver from the host, every request fails. The
  `x3d` tool supplies a local-file resolver confined as in
  [ADR-0038](0038-local-resolver-path-confinement.md).
- **At most one request per child per tick.** `tick()` runs every System repeatedly
  until events settle, so the System works only on the first run of a tick. A ready
  url is remembered for all sensors. A failed one moves that child to its next url.
  Embedded sources and `#Name` urls need no request.

Where the standard is silent:

| Case | Rule |
|---|---|
| Empty `url` with `load` TRUE | Counts as loaded |
| No children to watch | Reports success at once |
| A child used twice | Counted once in `progress` |
| Everything loaded at the first check | Sends `isLoaded`, `loadTime` and `progress`, and no `isActive` |
| Reset by a changed url | Sends no `isLoaded` FALSE by itself |
| Anchor with `#Name` | Loaded when that Viewpoint exists |

A host with windows of its own can change what a child waits for with
`setChildLoadPolicy`.

## Consequences

- The node stays plain data, so it saves and copies like any other.
- A resolver that blocks also blocks the tick. A host that fetches in the
  background returns `Pending`.

## Related

- [LoadSensor system](../../reference/subsystems/system-loadsensor.md)
- [Asset resolution](../../reference/subsystems/system-asset-io.md)
- [ADR-0045: Shared meshes](0045-shared-mesh-instancing.md)
