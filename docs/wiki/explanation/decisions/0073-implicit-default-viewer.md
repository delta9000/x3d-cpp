---
title: "ADR-0073: Unbound viewer head tracking"
summary: Head tracking works in a scene without a Viewpoint, and no node is created for it.
tags: [adr, viewpoint, host]
updated: 2026-12-23
related:
  - 0106-unbound-viewer-default-pose.md
  - ../../reference/subsystems/execution-context.md
  - ../../reference/subsystems/system-viewdependent.md
---

# ADR-0073: Unbound viewer head tracking

## Status

Superseded in part by [ADR-0106](0106-unbound-viewer-default-pose.md): without a bound
Viewpoint the viewer starts at (0 0 10), not at the origin. The rest stands.

## Context

Without a bound Viewpoint the view matrix was the identity and ignored
`setHeadPose`, so head tracking did nothing. A host had to insert a Viewpoint of its
own.

## Decision

- Head tracking applies after the unbound viewer's starting pose, as it does for a
  Viewpoint.
- `setViewerWorldPose` still overrides everything.
- No node is created. `boundViewpoint()` stays null, so a host can tell that the
  scene has none. Navigation still needs a bound Viewpoint.

The starting pose was kept at the world origin to avoid changing existing scenes.
ADR-0106 moved it to the standard's default.

## Consequences

A host needs no artificial Viewpoint for tracking. One that wants another starting
pose sets it with `setViewerWorldPose` or a node.

## Related

- [Execution context](../../reference/subsystems/execution-context.md)
- [View-dependent system](../../reference/subsystems/system-viewdependent.md)
