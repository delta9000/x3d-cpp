# EnvironmentalSensor — conformance

_Generated. Levels 1,2,3 · 3 nodes · profiles: Interactive, Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| ProximitySensor | 1 | ✓ | — | ? | AUD-ENV-2, AUD-ENV-3, AUD-ENV-4, AUD-ENV-5, ENV-03, ENV-04, ENV-06, ENV-07, ENV-08, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, SENSOR-REMOVAL-DEACTIVATES, SENSOR-SWITCH | X3DChildNode, X3DEnvironmentalSensorNode, X3DSensorNode |
| TransformSensor | 3 | ✓ | — | ? | ENV-01, EXTRACT-TRANSFORMSENSOR-TARGET, META-EXTENDED-ATTRIBUTES-WRITE, NESTED-SENSOR-LOD-WORLD, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, SENSOR-REMOVAL-DEACTIVATES, SENSOR-SWITCH, TRANSFORMSENSOR-EMPTY-TARGET, TRANSFORMSENSOR-SCALE | X3DChildNode, X3DEnvironmentalSensorNode, X3DSensorNode |
| VisibilitySensor | 2 | ✓ | — | ? | AUD-ENV-2, AUD-ENV-3, ENV-05, ENV-06, ENV-07, ENV-09, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, SENSOR-REMOVAL-DEACTIVATES, SENSOR-SWITCH | X3DChildNode, X3DEnvironmentalSensorNode, X3DSensorNode |

## Findings

- **ENV-01** [critical/CLOSED] — §22.4.2: TransformSensor has no System — node inert (no isActive/position/orientation_changed).
  - Fixed — ViewDependentSystem now enrolls TransformSensor in attach() and dispatches an updateTransform() branch each tick. Tracks targetObject's world AABB against a sensor-local box (center + size), fires isActive/enterTime/exitTime on boundary transitions, and while inside emits position_changed / orientation_changed relative to center in the sensor's local frame. ENV-04 change-gating (emit only on actual change) + ENV-07 disable-deactivates mirror ProximitySensor. 6 new tests in view_dependent_test.cpp (Enter, Exit, PositionChanged, ChangeGate, DisableFiresExit, NullTarget). Also added TransformSystem::worldTransformAny(n) + X3DExecutionContext passthrough + worldBounds routed through it — required so targetObject reachable via both a non-Transform reference AND a Transform ancestor still resolves through the Transform ancestor (the scene-graph walk-from-roots picks the wrong path). worldTransformAny reads localMatrix() live each call (mid-tick setF on translation reflects immediately, unlike the cached worldTransform which only refreshes via propagate() at tick end).
- **ENV-06** [major/CLOSED] — §22.4.1, 22.4.3: Dynamic removal of an active sensor doesn't fire isActive FALSE/exitTime (no detach).
  - update() computes active-path reachability from scene roots (Switch/LOD aware, ADR-0034) and deactivates unreachable sensors via the existing deactivateIfActive path.
- **ENV-07** [major/CLOSED] — §22.4.1: enabled FALSE→TRUE with the viewer already inside doesn't re-fire isActive/enterTime.
- **SENSOR-SWITCH** [major/CLOSED] — §22.4, 22.4.3: Environmental sensors in non-selected Switch children / inactive LOD levels are still ticked (active) instead of treated as removed from the transformation hierarchy.
  - view_dependent_test.cpp: Sensors under unselected Switch and LOD branches remain inactive.
- **TRANSFORMSENSOR-SCALE** [major/CLOSED] — §22.4.5: TransformSensor extracts orientation_changed from a scale-bearing relative matrix — a uniform 3x scale collapses the reported angle to 0; non-uniform scale can emit a NaN SFRotation into the route graph.
  - TransformSensor now orthonormalizes the relative matrix basis before extracting orientation; degenerate zero-scale bases retain the last valid rotation (identity initially). Covered by testTransformSensorScaleRotation in view_dependent_test.cpp (uniform and non-uniform scale, plus zero scale).
- **AUD-ENV-3** [major/CLOSED] — §22.4.1, 22.4.3: DEF/USE sensor instances are evaluated through one transform path, not the union of all instances.
  - ProximitySensor and VisibilitySensor now evaluate the union of per-path boxes, limited to active paths by ADR-0034. Covered by proximity_sensor_uses_union_of_active_instances and visibility_sensor_uses_union_of_active_instances.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **NESTED-SENSOR-LOD-WORLD** [major/FIXED] — §ISO/IEC 19775-1 22.4.5, 23.4.3: A TransformSensor or LOD under a Transform now uses that Transform's world matrix; before, the first-path world lookup returned identity for non-Transform nodes, so a nested sensor box and LOD distance ignored every ancestor transform, and the sensor box also ignored its own frame's scale.
  - TransformSystem::worldTransform falls back to the nearest Transform ancestor. Tests: view_dependent_test testTransformSensorBoxScalesWithParent and testLodUnderTranslatedTransform.
- **TRANSFORMSENSOR-EMPTY-TARGET** [major/FIXED] — §22.4.2: A TransformSensor whose targetObject had no geometry (an empty Transform) never activated, because its bounds were empty; a moved sensor frame was reported a frame late.
  - ViewDependentSystem::updateTransform treats a target with empty bounds as the point at its own origin, and reads the sensor's frame live (worldTransformAny), as it already did the target's. Tests: tests/scenes/EnvironmentalSensor/moving-frame-reports-stationary-target, tests/scenes/EnvironmentalSensor/viewer-motion-drives-monitored-target.
- **EXTRACT-TRANSFORMSENSOR-TARGET** [minor/FIXED] — §ISO/IEC 19775-1 §22.4.2: A TransformSensor's targetObject is tracked, not rendered a second time under the sensor.
  - SceneExtractor's walk skips the targetObject field as it skips a pick sensor's pickTarget. Test: scene_extractor_delta_contract_test.cpp "a TransformSensor's targetObject is not drawn again".
- **ENV-03** [minor/CLOSED] — §22.4.1: centerOfRotation_changed never emitted.
  - ProximitySensor and GeoProximitySensor emit centerOfRotation_changed (bound Viewpoint's centerOfRotation in the sensor's frame) under LOOKAT, change-gated.
- **ENV-04** [minor/CLOSED] — §22.4.1: position/orientation_changed fire every tick even when the viewer is still (no change-gate).
  - Pose outputs are change-gated. Sensor orientation uses the shared rigid-matrix conversion, preserving X- and Z-axis half-turns instead of substituting a Y-axis turn. Covered by proximity_sensor_half_turn_orientation_preserves_camera_basis.
- **ENV-05** [minor/CLOSED] — §22.4.3: Cone (not frustum) test → false isActive=FALSE in wide-aspect periphery.
  - Six view-frustum planes from Viewpoint.fieldOfView (smaller angle) + ViewVolume aspect; per-axis so wide aspect widens only the horizontal half-angle.
- **ENV-08** [minor/CLOSED] — §22.4.1: enter/exitTime use tick now, not the interpolated boundary-crossing time.
  - ProximitySensor interpolates enter/exitTime along the viewer's straight-line motion between ticks (box crossing); VisibilitySensor keeps tick now (no geometric boundary).
- **ENV-09** [minor/CLOSED] — §22.4.3: Visibility radius uses local (unscaled) size, ignoring ancestor scale.
  - The sensor box is transformed to world by worldTransformAny (full ancestor matrix, scale included) before the frustum test.
- **AUD-ENV-2** [minor/CLOSED] — §22.4.1: Disabling an active sensor emits exitTime.
  - Disabling an active ProximitySensor or VisibilitySensor now emits isActive FALSE for routed state (following §20.4.2 pointing-sensor precedent) but no exitTime. Covered by disabling_proximity_sensor_sends_no_exit_time and disabling_visibility_sensor_sends_no_exit_time.
- **AUD-ENV-4** [minor/CLOSED] — §22.4.1: No position_changed/orientation_changed at exit time.
  - ProximitySensor now emits changed position and orientation at the exit instant. Covered by proximity_sensor_reports_position_on_exit.
- **AUD-ENV-5** [minor/CLOSED] — §22.4.1: centerOfRotation_changed fires without LOOKAT in the bound NavigationInfo.
  - ProximitySensor now emits centerOfRotation_changed only while the bound NavigationInfo includes LOOKAT. Covered by proximity_center_of_rotation_requires_lookat and testProximityCenterOfRotationChanged.
- **SENSOR-REMOVAL-DEACTIVATES** [minor/FIXED] — §22.4.1, 22.4.2, 22.4.3: Removing an active environmental sensor with removeChildren reported no isActive FALSE or exitTime; the node detached first.
  - System::beforeDetach runs for every node leaving the scene before it is marked removed, and the events it posts drain in the removal's timestamp. ViewDependentSystem deactivates an active sensor there. Test: tests/scenes/EnvironmentalSensor/visible-removal-and-reinsertion-timestamps.

