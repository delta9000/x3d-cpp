---
title: "ADR-0068: Room anchoring through sensor composition"
summary: Content fixed to a CAVE room uses a sensor that drives a standard Transform, in the opt-in extension layer.
tags: [adr, ext-firewall, cave, sensors, transforms, externproto]
updated: 2026-12-23
related:
  - ../../reference/subsystems/ext-firewall.md
  - 0001-ext-firewall.md
---

# ADR-0068: Room anchoring through sensor composition

## Status

Accepted for the opt-in extension layer (`X3D_CPP_BUILD_EXT`).

## Context

A CAVE host maps the world into its physical room, and navigation changes that
mapping. Some content has to stay fixed in the room while the user moves. Drawing,
picking, bounds, lights and sensors must agree on where it is. No standard node
reports the room's position or a tracked device's pose.

## Decision

Two native sensors and one prototype live in `runtime/ext/`, declared through
EXTERNPROTO:

| Name | Purpose |
|---|---|
| `RoomFrameSensor` | Outputs the room's translation, rotation and scale in the world |
| `RoomGroup` | A PROTO: a standard Transform driven by a RoomFrameSensor through ROUTEs |
| `TrackedDeviceSensor` | Outputs a device's pose, buttons and joystick |

The events settle in the same tick, before extraction and picking, so nothing else
in the runtime needs to know about rooms.

**RoomGroup placement.** No Transform may lie between a RoomGroup and the world
root, not even an identity one that could be animated later. A RoomGroup inside a
Layer is not allowed either, because a Layer has its own viewpoint. The extension
reports both as warnings.

**Room matrix.** It must be a rotation, a translation and one positive scale. Small
rounding errors are corrected. Anything else deactivates the sensor and keeps the
last valid pose.

**Device poses are in world coordinates**, wherever the sensor sits. Content inside
a RoomGroup uses `roomPosition_changed` and `roomOrientation_changed`. Routing the
world outputs into it applies the room twice.

## Consequences

**Positive:**

- The core and the generated bindings are unchanged.
- Without the extension, the PROTO fallback still shows the children, but does not
  fix them to the room.

**Trade-offs / costs:**

- World transforms are 32-bit floats, so room content far from the world origin can
  jitter.
- Moving the room updates every placement fixed to it.
- The host must use one navigation state for ticks, picking and drawing.

## Alternatives rejected

- **A native RoomGroup node.** Every traversal would need to treat it as a frame of
  its own.
- **A flag on render items.** Drawing would be right and picking wrong.
- **A Layer.** It brings its own navigation and viewpoint and still does not know
  where the room is.

## Related

- [Ext firewall](../../reference/subsystems/ext-firewall.md)
- [ADR-0001: Ext firewall](0001-ext-firewall.md)
