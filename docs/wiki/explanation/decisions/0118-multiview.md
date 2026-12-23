---
title: "ADR-0118: Multiple views of one viewer"
summary: A tracked viewer drives scene events while a host can select an eye for extraction and picking.
tags: [adr, view-dependent, sensors, extraction]
updated: 2026-12-23
related:
  - ../../reference/subsystems/system-viewdependent.md
  - ../../reference/c-api/index.md
  - 0065-absolute-viewer-world-pose.md
---

# ADR-0118: Multiple views of one viewer

## Status

Accepted

## Context

Two stereo eyes can fall on opposite sides of an LOD range. A CAVE wall
can have an asymmetric projection and its own up direction. X3D exposes a
single `level_changed` field (§23.4.3) and one pose per active sensor.
Routing a separate event for every draw would make scene behaviour depend
on which walls a renderer draws and in what order.

## Decision

The layer's tracked viewer is the canonical eye. The host can supply
additional eyes for the navigation layer and select one on each extraction
or ray query. Only a tick advances scene behaviour. The X3D clauses define
the following inputs. The choice of how to share them across views is an
SDK convention.

| Consumer | Rule and reason |
|---|---|
| LOD (§23.4.3) | The canonical placement announces the tracked viewer's level. Each indexed placement measures its own local distance. Forced transitions advance at most one level per tick per path and view, even if the host reads a view several times. |
| Billboard (§23.4.1) | Orient local +Z towards the selected eye, subject to the authored axis. Viewer alignment also uses that eye's up vector. Extraction and indexed picking use the same frame. |
| ProximitySensor (§22.4.1) and GeoProximitySensor (§25.3.8) | One moving viewer supplies position, orientation and crossing times. A union of eyes could give an entry and exit on different trajectories. |
| TransformSensor (§22.4.2) | Test the target against the active sensor placements in the canonical hierarchy. The target's relative pose is independent of the display eyes. |
| VisibilitySensor (§22.4.3) | A region can be in view on any wall. Test the union of supplied frusta over the canonical hierarchy's active placements. |
| GeoLOD (§25) | All eyes share the loaded child set. Loading, unloading and `children` events belong to the canonical scene. |

Switch and LOD gate sensor paths using the canonical hierarchy. Pointer
events, picking sensors, navigation, ViewpointGroup range tests, viewAll,
and sound use the same viewer so interaction and simulation do not change
between draws. Pixel rays use the selected wall projection. Navigation measures
pivot pans and framing against the union of walls in the viewer frame.
Avatar collision uses the LOD level displayed to that viewer and treats
Billboard as a group (§23.4.2).

Lights, projectors, clip planes and local fog below an indexed LOD or
Billboard follow the geometry's selection and orientation. Other layers
and RenderedTexture scenes keep their own cameras. The host
projects each indexed draw. Bound camera descriptors continue to describe the layer.
With per-view pixel sizes, indexed layout follows the navigation layer's host
projection. Otherwise it uses the layer camera and surface. The host also supplies the
camera axes for particle sprites and the projection for Gaussian splats.

## Consequences

The event stream is independent of view order and of the number of render
passes. A host that needs a particular head position supplies it through
the viewer pose. The host must keep the same view slots across ticks to
preserve forced transition histories. These histories add a bounded walk
per usable view in scenes with forced transitions.

One extractor owns one live set. Switching views replaces that set, so a
renderer consumes the placements for one eye before requesting the next.
This keeps render item layouts and the unindexed feed unchanged.

## Related

- [View-dependent behaviour](../../reference/subsystems/system-viewdependent.md#multiple-views)
- [Absolute viewer world pose](0065-absolute-viewer-world-pose.md)
- [C API](../../reference/c-api/views.md#multiple-views)
- [C API](../../reference/c-api/index.md)
