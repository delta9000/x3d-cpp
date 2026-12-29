---
title: View-dependent behavior
summary: LOD and environmental sensor events, multiple view volumes, and per-eye LOD selection and Billboard rotation.
tags: [subsystem, view-dependent, lod, visibility, transform-sensor, billboard, sensors]
updated: 2026-12-29
related:
  - ../../explanation/decisions/0118-multiview.md
  - ../../explanation/architecture.md
  - system-viewpointbind.md
  - dirty-bounds-transform.md
  - extract.md
  - execution-context.md
  - sensors.md
---

# View-dependent behavior

The view-dependent system evaluates the tracked viewer during each tick. Extraction and picking can use an additional eye for each display.

1. LOD level selection — computes eye-to-center distance in each LOD node's local frame, applies the §23.4.3 step function, clamps to the child count, and fires `level_changed` on transitions.
2. Environmental sensor edge detection — evaluates `ProximitySensor` (viewer in box, §22.4.1), `VisibilitySensor` (box against viewing volumes, §22.4.3) and `TransformSensor` (§22.4.2).
    - A [TransformSensor](#transformsensor) compares its box with the target's bounds in its own coordinate system.
    - Removing an active sensor from the scene posts isActive FALSE and exitTime in the removal's timestamp (`beforeDetach`).
    - Disabling an active sensor posts isActive FALSE (§20.4.2) and exitTime (§22.4.1) in the tick that applies `enabled`.
    - Proximity and Visibility sensors evaluate the union of their active DEF/USE paths.
    - A cached visit-once pass identifies subtrees with sensors; the active per-path walk skips other subtrees and uses ADR-0037's `WalkBudget` with a 100,000-visit per-update cap, exposing truncation through `budgetExceeded()`.
    - The cache refreshes after node-reference, `visible` or `LayerSet.order` changes. It includes unselected Switch children and LOD levels, so an animated transform or a selection change keeps it.
    - A second cache of the same kind holds the paths to `forceTransitions` LODs; the once-per-tick level step (one walk per view) enters only those paths.
    - Every ProximitySensor and TransformSensor entry sends both pose fields. Between entry and a normal exit each field is sent when its value changes (ENV-04, AUD-ENV-4). A removal that leaves no occupied placement sends both fields using the last occupied pose. If another placement remains occupied, the shared sensor stays active. `centerOfRotation_changed` requires LOOKAT in the bound NavigationInfo.
    - Sensors reachable only through a non-selected `Switch` child or inactive `LOD` level are treated as removed from the hierarchy (ADR-0034): `update` computes active-path reachability from the scene roots each tick and deactivates any attached sensor it does not reach.
    - A `size` of -1 -1 -1 is an unbounded region (X3D 4.1 §22.3.1): the viewer or target is inside wherever it is, and a VisibilitySensor is visible in every view. Any other size with a negative component is an empty region. So is a size with a zero component, except for a VisibilitySensor: its flat box is a rectangle, line or point that is visible while in view, also at the default size 0 0 0.
    - ProximitySensor `enterTime`/`exitTime` are the interpolated boundary-crossing times along the viewer's straight-line motion between ticks. With no motion to interpolate (enabling with the viewer inside, a box moved onto or off a still viewer, a segment that misses the box because the box or its frame changed) the time is the tick `now`; motion made while the sensor was disabled is not interpolated. VisibilitySensor uses the tick `now`.
3. Billboard rotation math — a standalone, header-only helper that computes the local rotation matrix that faces a Billboard node toward the viewer; consumed directly by `SceneExtractor` and `PickSystem` during their per-path walks.

## TransformSensor

The bounds of `targetObject` are taken into the sensor's coordinate system and tested against its box
there. Ancestor Transforms so move, scale and rotate the box, and a rotated box senses only itself, not
its world-aligned bounds.

| Part | Rule |
|---|---|
| A target with no geometry, such as an empty Transform | The point at its own origin |
| `position_changed` | The centre of the target's bounds, in the sensor's coordinate system, not measured from `center` |
| `orientation_changed` | The target's axes, in the same system |
| Timing | Both frames are read live, so a transform written earlier in the tick is reported in that tick |

`ViewDependentSystem` emits LOD and sensor events during a tick. Extraction and picking compute Billboard rotations and select LOD children for each placement using the helpers in `Billboard.hpp` and `LODSelection.hpp`.

Proximity sensor orientation uses `rotationFromMatrix` to convert the viewer's
forward/up basis in sensor coordinates. X- and Z-axis half-turns preserve that
basis. A zero forward vector returns the identity orientation.

- The viewer pose comes from the bound Viewpoint, navigation, and relative
  head tracking, or from the host's persistent
  `setViewerWorldPose(cameraToWorld)` override.
- With no bound Viewpoint, the viewer starts at the Viewpoint default position
  (0 0 10) and head tracking composes after it, so LOD, Billboards, and sensors
  follow a tracked viewer in scenes that author no Viewpoint.
- All of these feed the same camera queries.
- Set the pose before ticking.
- See
  [ADR-0065](../../explanation/decisions/0065-absolute-viewer-world-pose.md)
  and [ADR-0106](../../explanation/decisions/0106-unbound-viewer-default-pose.md).

## Multiple views

Call `RuntimeSession::setViews` or `X3DExecutionContext::setViews` before the
tick with up to 16 `ViewVolume` records. A successful call copies and replaces
the list. An empty list clears it. A count above 16, non-finite eye data, zero
up, a size with one side missing or negative, or a missing view-dependent
system returns `false` and leaves the list intact.

| `ViewVolume` field | Meaning |
|---|---|
| `worldToClip` | Column-major world-to-clip matrix with `-w <= x,y <= w` |
| `depth` | `ClipDepth::MinusOneToOne` (GL, the default) or `ClipDepth::ZeroToOne` (`0 <= z <= w`). Each accepts forward and reversed depth. |
| `eye` | Optional `ViewEye`: world position and nonzero world up vector (default `0 1 0`) |
| `pixels` | Width and height; `0 x 0` means unknown |

```cpp
// leftClip and rightClip include the world-to-eye transforms.
using x3d::sdk::ClipDepth, x3d::sdk::ViewEye, x3d::sdk::ViewVolume;
std::array views{
    ViewVolume{leftClip, ClipDepth::ZeroToOne, ViewEye{{-0.032f, 0, 5}}, {1920, 1080}},
    ViewVolume{rightClip, ClipDepth::ZeroToOne, ViewEye{{0.032f, 0, 5}}, {1600, 900}}};
if (session->setViews(views)) {
  session->tick(now);
  for (std::size_t i = 0; i < views.size(); ++i) {
    auto frame = session->fullSnapshot(i);
    for (auto id : frame.added)
      draw(views[i].worldToClip, session->extractor().item(id));
  }
}
```

`setViewVolumes` takes the same facts as parallel spans with one depth range
for all of them.

An infinite far matrix produces a constant half-space, so no far distance is needed.
On indexed navigation-layer draws and picks, Layout, ScreenGroup and ScreenFontStyle
use the wall axes from inverse clip X and Y. Each axis spans `2w / scale` metres at
the placement depth, divided by the viewport's pixel count on that axis.
The outer layout centres on the wall's projected centre. Omitting sizes preserves
the layer camera and surface for layout. With sizes supplied, the clip matrix,
eye position and pixel dimensions determine the [layout surface](extract.md#one-delta-per-tick-contract).

With matrices alone, a perspective eye is the homogeneous point
`inverse(worldToClip) * (0,0,1,0)` divided by its W. Clip +Y gives the up
direction after removing its homogeneous point component. Supply explicit
eyes for parallel projections or matrices without a usable inverse.
A non-finite matrix leaves its slot unusable. Other indices stay unchanged.
`context().viewEye(i)` returns a borrowed pointer until the next setter,
or null for an absent or unusable eye. `viewCount()` and `viewProjection(i)`
give the number of slots and the inverse projection of a slot. Finite matrices still participate
in VisibilitySensor tests even when no eye can be derived.

| Operation | Viewer and lifetime |
|---|---|
| `fullSnapshot(i)`, `delta(i)` on the session or extractor | The navigation layer uses eye `i` for LOD, Billboard and visibility-distance hints. Consume one feed before requesting another. Switching views in a delta removes the previous live IDs and adds the new set, including within a tick. Repeated reads of the same view follow the usual delta rules. |
| `context().pickForView(ray, i)`, `session->pickAll(ray, capacity, i)` | Test the navigation layer with eye `i` without changing the feed or pointer. The ray is in world coordinates. Item IDs refer to the last extracted feed. |
| `cameraRay(ctx.cameraOf(ctx.activeLayer(), i), region, px, py)` | Unproject a lower-left pixel through view `i`. The extractor camera follows the selected draw. An omitted index defaults to slot zero for pixel rays. |
| Unindexed calls | Use the tracked viewer. Camera descriptors, `cameraChanged` and layout frames still describe the layer's camera. The host uses its own clip matrix to draw each view. |

Indexed extraction and pick calls with an absent or unusable eye throw
`std::out_of_range`. The tracked viewer alone drives `level_changed`, ProximitySensor and GeoProximitySensor.
TransformSensor tests its target in the canonical hierarchy. VisibilitySensor
tests that hierarchy against the union of frusta. A forced LOD maintains
separate histories for the tracked viewer and each indexed path. Keep the
same slot order across ticks. Clearing a slot discards its history.

The [C API](../c-api/views.md#multiple-views) uses the same indices. In Python,
call `session.set_views(views)` with one `View` per view. Pass `view=i` to `snapshot`, `delta` or
`pick(origin, direction)`. Use `session.pick_pixel(i, x, y)` for a lower-left
pixel in view `i`. Read each placement's column-major world matrix
with [`session.item_transform(item_id)`](../python-api.md#render-feed) while that feed is live.

See [ADR-0118](../../explanation/decisions/0118-multiview.md) for the rules
for layers, GeoLOD, offscreen scenes and other view-dependent behaviour.

## Key files

| File / directory | Role |
|---|---|
| `runtime/events/ViewDependentSystem.hpp`, `runtime/events/ViewDependentSystem.cpp` | `ViewDependentSystem` class (a `System`): `attach`, `update`, sensor/LOD tracking, observer seams |
| `runtime/scene/Billboard.hpp` | `billboardLocalMatrix` free function (§23.4.1), using `runtime/math/Vec3.hpp`; no `X3DExecutionContext` dependency |
| `runtime/scene/LODSelection.hpp` | `traversedChild()` selects the active Switch child or LOD level for a path |
| `runtime/events/X3DSceneBridge.hpp` | `attachViewDependent(Scene&, X3DExecutionContext&)` — production wiring: scene walk + per-node `attach` call |
| `runtime/scene/tests/view_dependent_billboard_lod_test.cpp` | Camera pose, Billboard orientation, LOD and GeoLOD |
| `runtime/scene/tests/view_dependent_proximity_sensor_test.cpp` | ProximitySensor and GeoProximitySensor |
| `runtime/scene/tests/view_dependent_visibility_test.cpp` | VisibilitySensor, hidden subtrees and visibility limits |
| `runtime/scene/tests/view_dependent_transform_sensor_test.cpp` | TransformSensor |
| `runtime/scene/tests/view_dependent_sensor_paths_test.cpp` | Sensor attachment order, active scene paths and removal |

`ctest -R x3d_geometry_scene` runs the geometry and scene suites.

## Interfaces and seams

### Exposed interface

`ViewDependentSystem` is a `System` (from `runtime/events/X3DSystem.hpp`) registered via `ctx.addSystem(...)`.

```cpp
// runtime/events/ViewDependentSystem.hpp
class ViewDependentSystem : public System {
public:
  // Called once per node during scene setup. Registers LOD, ProximitySensor,
  // GeoProximitySensor, VisibilitySensor and TransformSensor nodes.
  void attach(X3DNode *node, X3DExecutionContext &ctx) override;

  void update(double now, X3DExecutionContext &ctx) override;

  // Test/observer seam: fired when an LOD's announced level changes.
  void setLevelChangedHook(std::function<void(X3DNode *, int)> h);

  // Test/observer seam: fired on each sensor active/inactive edge.
  void setSensorHook(std::function<void(X3DNode *, bool, double)> h);

  // The frusta VisibilitySensor tests; set through X3DExecutionContext::setViews.
  void setViews(std::span<const ViewVolume> views);
};
```

Billboard rotation is a free function — no class, no registration:

```cpp
// runtime/scene/Billboard.hpp
// §23.4.1: returns the local rotation matrix for a Billboard node.
// parentWorldM = world transform of the Billboard's parent frame.
// axisOfRotation == (0,0,0) selects viewer-alignment mode.
Mat4 billboardLocalMatrix(const Mat4 &parentWorldM,
                          const SFVec3f &cameraWorldPos,
                          const SFVec3f &viewerUpWorld,
                          const SFVec3f &axisOfRotation);
```

LOD level computation is also a free inline:

```cpp
// §23.4.3 step function L(d): returns the zero-based level index.
// Empty range -> 0 (browser choice: highest detail).
int lodSelectLevel(const X3DNode &lod, double distToCenter);
```

### Seam points

- `X3DExecutionContext` (query side) — `update` reads `ctx.cameraWorldPosition()`, `ctx.cameraPose(layer)`, `ctx.worldTransformAny(node)`, `ctx.cameraWorldUp()`, and `ctx.boundViewpoint()` to obtain viewer pose and per-node world transforms. All of these are provided by [Execution context](execution-context.md).
- `ctx.postPhysicalEvent(node, field, value)` — all sensor and `level_changed` events are posted through the cascade; the cascade propagates them along any routes that consume them. See [Event cascade](event-cascade.md).
- `attachViewDependent` is declared in `runtime/events/X3DSceneBridge.hpp` and defined in `X3DSceneBridge.cpp`. The caller invokes `attachViewDependent(scene, ctx)` after `ctx.buildSceneGraph(scene)`.
- In `runtime/extract/SceneExtractor.cpp`, `placementFrame()` and `worldAlongPath()` call `billboardLocalMatrix()` for the current path. `visitPlacementChildren()` (`runtime/scene/PlacementTraversal.cpp`) calls `traversedChild()` to select the Switch child or LOD level. See [Extract](extract.md).
- `PickSystem.cpp` calls `billboardLocalMatrix` so ray picks use the view-rotated geometry.
- [Host view volumes](#multiple-views) replace the bound-viewpoint frustum. With no finite matrices each sensor uses its own layer's bound Viewpoint. The fallback uses the drawing surface aspect ratio. `fieldOfView` sets the angle along the shorter dimension, so a 2∶1 surface doubles the horizontal extent at any given depth and a 1∶2 surface doubles the vertical extent. The fallback tests four side planes and a plane through the eye, with no far plane. An OrthoViewpoint's volume is the box of its extents, fitted to the surface as the render camera is.
- Each supplied matrix defines six planes. A VisibilitySensor box counts as visible if it may meet any supplied frustum. A frustum excludes a box when one plane has all eight world-space corners strictly outside it.
- Active-path reachability — `update` walks `ctx.sceneRoots()` honouring `Switch.whichChoice` and the selected `LOD` level (ADR-0034) and deactivates unreachable sensors after a complete walk. A truncated walk preserves the state of unvisited sensors.
- Observer hooks (`setLevelChangedHook`, `setSensorHook`) — test/integration seam; not for production. Production consumers read sensor state by listening on the cascade or reading stored field values.

## Related

- [Architecture](../../explanation/architecture.md)
- [Execution context](execution-context.md)
- [Dirty Bounds / Transform](dirty-bounds-transform.md)
- [Sensors overview](sensors.md)
- [Extract](extract.md)
- [ViewpointBind System](system-viewpointbind.md)
