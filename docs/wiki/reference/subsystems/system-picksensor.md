---
title: Pick sensors
summary: The §38 Picking component — Line, Point, Primitive and Volume pick sensors tested against their pickTarget shapes each tick, with PickableGroup and layer filtering.
tags: [subsystem, sensors, picking]
updated: 2026-12-03
related:
  - sensors.md
  - system-pointing.md
  - execution-context.md
---

# Pick sensors

## Purpose

`PickSensorSystem` implements ISO/IEC 19775-1 clause 38. Each tick every
enabled pick sensor tests its own `pickingGeometry` against the shapes under
its `pickTarget` and posts what it picked. The test runs in
`System::beginTick`, before the tick's input events apply, so it sees the scene
the previous frame set up and reports at the start of the next one (§38.2.2):
a probe moved at one tick is reported at the following tick. Unlike the pointing sensors
([Pointing](system-pointing.md)) nothing drives it from outside: moving the
sensor or a target (by ROUTE, script or host write) is enough.

## Key files

| File | Role |
|---|---|
| `runtime/events/PickSensorSystem.hpp`, `runtime/events/PickSensorSystem.cpp` | The System: target placement, PickableGroup and layer filtering, the four sensors' tests, sort order and outputs |
| `runtime/scene/ConvexOverlap.hpp` | `convex::Volume` (sphere, box, cylinder, cone, convex hull under an affine matrix), GJK `intersects()`, `contains()`; tolerances scale with the shapes, so small ones resolve like large ones |
| `runtime/scene/PickSystem.cpp` | `intersectGeometryHit()`: the analytic narrow phase with normal and texture coordinate |
| `runtime/events/X3DSceneBridge.cpp` | Registers the System in `attachStandardRuntime` |

## Behavior

### Candidates

| Rule | Behaviour |
|---|---|
| Placement | One scene walk per tick places every `pickTarget`; a DEF/USE target is tested at each place it appears. A target outside the scene graph is placed by the transform index |
| Traversal | A Switch's chosen child, an LOD's `level_changed` level (distance measured through §36 layout frames, as ViewDependentSystem does); not a RenderedTexture's scene |
| Nested sensors | A pick sensor inside a target is skipped with its own targets (§38.3.2) |
| Inline | A hit inside an Inline reports the Inline (§38.2.3) |
| ParticleSystem | Tested as its live QUAD, TRIANGLE or GEOMETRY particles from the previous tick and reported as the ParticleSystem; POINT, LINE and SPRITE particles cannot be picked (§40.2.5; see [Particle systems](particles.md)) |
| Rendering | `pickTarget` and `pickingGeometry` are not drawn under the sensor; a target is drawn where the scene places it |
| `pickable` | A PickableGroup with `pickable` FALSE, above or inside the target, removes its subtree; a Layer or LayoutLayer with `pickable` FALSE removes its targets (§35.3.1) |
| `objectType` | Every PickableGroup on the path, and the Layer or LayoutLayer that holds it, must match the sensor. A shape outside any PickableGroup in a layer of `"ALL"` is `"ALL"`. `"NONE"` on either side matches nothing; `"ALL"` on either side matches everything |
| `matchCriterion` | Against each group's labels: `MATCH_ANY` one shared label, `MATCH_EVERY` all the sensor's labels, `MATCH_ONLY_ONE` exactly one shared label |

### Tests

`intersectionType` `BOUNDS` (the default) tests the pickingGeometry against the
target geometry's local bounding box, placed by the target's transform.
`GEOMETRY`, and any other value, tests the geometry itself.

| Sensor | pickingGeometry | GEOMETRY test | Sort distance |
|---|---|---|---|
| LinePickSensor | IndexedLineSet, LineSet segments | Every crossing along each segment: analytic Sphere, Box, Cone, Cylinder; every other tessellated geometry by its triangles. A segment lying in the plane of the triangles hits where it crosses the face's edges, or at its start when it lies wholly inside (§38.4.1) | Segment's first vertex to the crossing |
| PointPickSensor | PointSet points | Point inside an analytic primitive, or inside a closed triangle mesh (ray parity) | None: CLOSEST acts as ANY, ALL_SORTED as ALL |
| PrimitivePickSensor | Box, Cone, Cylinder, Sphere (side/top/bottom flags ignored) | GJK against an analytic target, or against each triangle, segment or point of a tessellated one; a primitive wholly inside a closed mesh also picks it | Cone apex, else centre, to the target's bounds centre |
| VolumePickSensor | Any geometry, as its convex hull | A target vertex inside the hull (§38.4.5) | Hull bounds centre to the target's bounds centre |

Transforms, including non-uniform scale, apply to sensor and target alike.

### Outputs

| Field | Value |
|---|---|
| `pickedGeometry` | The picked geometry nodes (or Inlines), by `sortOrder`: `ANY` the first in pickTarget order, `CLOSEST` (default, and any unknown value) the nearest, `ALL` all in pickTarget order, `ALL_SORTED` all nearest first |
| `pickedPoint` (Line) | Every crossing of the picked geometry, nearest the segment start first, in the sensor's local frame |
| `pickedNormal` (Line) | The surface normal at each crossing, in the sensor's local frame; BOUNDS on a flat target gives the side facing the segment's start |
| `pickedTextureCoordinate` (Line) | The texture coordinate at each crossing: (s, t, r) from a TextureCoordinate3D or 4D, else the first 2D set with r = 0 |
| `pickedPoint` (Point) | The picking points inside the picked geometry, in the sensor's local frame |
| `isActive` | TRUE while anything is picked |

Each output is posted when its value changes. Disabling a sensor posts
`isActive` FALSE once and stops evaluation.

## How it is tested

| Test | Covers |
|---|---|
| `runtime/events/tests/pick_sensor_test.cpp` | LinePickSensor wiring, `enabled`, sensor `objectType` NONE |
| `runtime/events/tests/pick_sensor_component_test.cpp` | Every sensor in GEOMETRY and BOUNDS, sortOrder, PickableGroup and layer rules, nested sensors, frames, scaled volumes, an interpolated target |
| `runtime/events/tests/pick_sensor_surface_test.cpp` | Crossing points, normals and texture coordinates against the shapes' equations, flat BOUNDS targets, millimetre shapes, PickableGroup scope |
| `runtime/scene/tests/convex_overlap_test.cpp` | Overlap and point tests against exact answers, from tiny to huge shapes |

## Related

- [Sensors overview](sensors.md)
- [Pointing sensors](system-pointing.md)
