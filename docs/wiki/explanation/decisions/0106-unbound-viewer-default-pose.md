---
title: "ADR-0106: The unbound viewer stands at the Viewpoint default pose"
summary: "With no bound Viewpoint the camera and listener start at (0 0 10) looking down -Z, and head tracking composes after that pose."
tags: [adr, viewpoint, sound, host]
updated: 2026-12-06
related:
  - ../../reference/subsystems/execution-context.md
  - ../../reference/subsystems/system-viewpointbind.md
  - ../../reference/subsystems/system-viewdependent.md
  - ../../reference/subsystems/sound.md
  - 0073-implicit-default-viewer.md
---

# ADR-0106: The unbound viewer stands at the Viewpoint default pose

## Status

Accepted. Supersedes the origin base of
[ADR-0073](0073-implicit-default-viewer.md); its head-tracking and no-node
rules stand.

## Context

ADR-0073 kept the viewer of a scene with no bound Viewpoint at the world
origin with identity orientation. A browser shows such a scene from the
Viewpoint default position (0 0 10) (§23.3.1, §23.4.7), so LOD selection,
proximity and visibility sensors, Billboards, sound attenuation and the
extracted camera all differed from what an author sees. The origin was kept
only because sound and GeoLOD fixtures encoded it (finding
BIND-UNBOUND-ORIGIN).

## Decision

`X3DExecutionContext::defaultViewerPose()` is a translation to (0 0 10) with
the default orientation. With no bound Viewpoint it is the camera base of the
navigation layer (`viewerBasePose()`) and of any other layer queried through
`viewMatrix(layer)`. Head tracking composes after it, `setViewerWorldPose`
still overrides the whole camera, and binding rules (`jump` FALSE keeps the
relative camera) start from it.

No node is created: `boundViewpoint()` stays null and
`boundViewpointWorldPose()` stays identity, so a host can still tell that the
scene authored no Viewpoint.

A `SpatialSound` without a `ListenerPointSource` listens from the current view
of its layer (§16.4.13), as a `Sound` already did, so both follow the same
default viewer.

## Consequences

**Positive:**

- A scene without a Viewpoint selects LOD levels, fires sensors, faces
  Billboards and attenuates sound as a browser presents it.
- The extracted camera matches the framing an author expects without a host
  workaround.

**Trade-offs / costs:**

- Head poses are relative to (0 0 10) in such scenes; a host that fed absolute
  positions as relative head poses must subtract it or use
  `setViewerWorldPose`.
- Tests and recorded scene-suite baselines that assumed the origin were
  migrated: they bind an explicit Viewpoint at the origin, set the viewer pose,
  or expect (0 0 10).

## Related

- [Execution Context](../../reference/subsystems/execution-context.md)
- [Viewpoint binding](../../reference/subsystems/system-viewpointbind.md)
- [View-Dependent System](../../reference/subsystems/system-viewdependent.md)
- [Sound](../../reference/subsystems/sound.md)
