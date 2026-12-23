---
title: "ADR-0065: Absolute viewer world pose"
summary: "A host that tracks its viewer can set the camera's world pose directly, without touching the bound viewpoint."
tags: [adr, viewpoint, host]
updated: 2026-12-23
related:
  - ../../reference/subsystems/system-viewpointbind.md
  - ../../reference/native-host-contract.md
---

# ADR-0065: Absolute viewer world pose

## Status

Accepted

## Context

A host with its own navigation and head tracking knows the viewer's pose in world
coordinates. It had to undo the runtime's viewpoint and navigation offset every
frame to express that pose as a relative one.

## Decision

`X3DExecutionContext` gains three calls:

```cpp
bool setViewerWorldPose(const Mat4 &pose);
void clearViewerWorldPose();
Mat4 boundViewpointWorldPose() const;
```

- **`setViewerWorldPose`** takes a camera-to-world matrix and replaces the camera
  for the view matrix, sensors, LOD, Billboard, picking and extraction until it is
  cleared. Set it before `tick`.
- It returns `false` and keeps the previous pose for a matrix that is not a rigid
  transform within 1e-3. Smaller errors, such as drift from accumulated floats, are
  corrected.
- The bound viewpoint still supplies the projection. Viewpoint binding, navigation
  offsets and `setHeadPose` keep their own state, and clearing the pose returns to
  them.
- **`boundViewpointWorldPose`** returns the authored viewpoint in world coordinates
  without navigation, tracking or the override. It is the identity when nothing is
  bound.

## Consequences

- A host with its own navigation needs no matrix arithmetic to agree with the
  runtime.
- A wrong matrix is refused, so the host's mistake stays visible.

## Related

- [Viewpoint binding](../../reference/subsystems/system-viewpointbind.md)
- [Native host contract](../../reference/native-host-contract.md)
