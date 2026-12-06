# Navigation — conformance

_Generated. Levels 1,2,3 · 7 nodes · profiles: Interchange, Interactive, Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| Billboard | 2 | ✓ | — | — | EXTRACT-VISIBILITY-HINT-DELTA, GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| Collision | 2 | ✓ | — | ? | COL-1, COL-2, COL-3, CONF-NAV-COLLISION, ENC-VRML97-WRITE, GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DSensorNode |
| LOD | 2 | ✓ | — | — | ENC-VRML97-WRITE, GRP-ADDCHILDREN, LOD-1, LOD-DELTA-1, LOD-DISTANCE-RANGE, META-EXTENDED-ATTRIBUTES-WRITE, NESTED-SENSOR-LOD-WORLD, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, SENSOR-SWITCH | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| NavigationInfo | 1 | ✓ | — | ? | AUD-ENV-5, AUD-NAV-1, AUD-NAV-2, AUD-NAV-3, BIND-05, BIND-06, ENC-VRML97-WRITE, EXTRACT-VISIBILITY-HINT-DELTA, JSON-EMPTY-NUMERIC-MF, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBindableNode, X3DChildNode |
| OrthoViewpoint | 3 | ✓ | — | ? | AUD-NAV-4, BIND-01, BIND-02, BIND-03, BIND-04, BIND-05, BIND-06, BIND-07, BIND-08, BIND-09, FOV-TYPE, META-EXTENDED-ATTRIBUTES-WRITE, NAV-FLY-ROLL, NAV-SMALL-ROTATION, NAV-VIEWPOINT-CLIP-DISTANCES, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBindableNode, X3DChildNode, X3DViewpointNode |
| Viewpoint | 1 | ✓ | — | ◑ | AUD-NAV-1, AUD-NAV-2, AUD-NAV-4, AUD-NET-3, BIND-01, BIND-02, BIND-04, BIND-05, BIND-06, BIND-07, BIND-08, BIND-09, BIND-UNBOUND-ORIGIN, ENC-VRML97-WRITE, EXTRACT-VISIBILITY-HINT-DELTA, META-EXTENDED-ATTRIBUTES-WRITE, NAV-FLY-ROLL, NAV-LOOKAT-SCALE, NAV-SMALL-ROTATION, NAV-VIEWPOINT-CLIP-DISTANCES, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-UNIT, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBindableNode, X3DChildNode, X3DViewpointNode |
| ViewpointGroup | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |

## Findings

- **BIND-UNBOUND-ORIGIN** [minor/DEFERRED] — §23.3.1, 23.4.7: With no bound Viewpoint the runtime viewer (camera and listener) sits at the world origin with identity orientation, not at the Viewpoint default position (0 0 10) a browser presents for a scene without one.
  - Deliberate (ADR-0073): head tracking composes after the origin base; boundViewpoint() stays null and no node is created. Moving to (0 0 10) changed sound attenuation and GeoLOD fixtures that encode the origin contract, so it is deferred until those are migrated. Hosts that want spec framing bind an explicit Viewpoint or call setViewerWorldPose. Regression of the current behaviour: default_viewer_test.cpp.
- **BIND-01** [critical/CLOSED] — §23.2.3: Navigation writes back into authored position/orientation — corrupts authored values, breaks retainUserOffsets and ROUTE/Script readers (CAVE-critical).
  - CONF-VIEWNAV — needs a user-offset-state design (authored pose vs accumulated offset) before fixing BIND-01..08 as one cluster.
- **BIND-02** [critical/CLOSED] — §23.3.1: Viewpoint.navigationInfo field ignored — bound viewpoint never dispatches set_bind to its NavigationInfo.
  - CONF-VIEWNAV cluster.
- **COL-1** [critical/CLOSED] — §23.4.2: Collision isActive/collideTime never fire — no avatar-volume collision detection.
  - NavigationSystem fires isActive TRUE + collideTime on the enclosing enabled Collision nodes when avatar contact begins (FLY/WALK moves blocked avatarSize[0] short of geometry), keeps it while resting against the geometry, and isActive FALSE when it ends (collision_test case 1).
- **BIND-03** [major/CLOSED] — §23.3.1: dynamic_cast<Viewpoint*> in NavigationSystem disables navigation for non-Viewpoint viewpoints.
  - CONF-VIEWNAV cluster.
- **BIND-04** [major/CLOSED] — §23.3.1: retainUserOffsets never tracked (follows from BIND-01).
  - CONF-VIEWNAV cluster.
- **BIND-05** [major/CLOSED] — §23.4.4: Viewpoint-bind transition (transitionType/Time, transitionComplete) only fired for LOOKAT, not on set_bind.
  - CONF-VIEWNAV cluster.
- **BIND-06** [major/CLOSED] — §7.2.2: Deleted bound node doesn't behave as set_bind FALSE (raw ptrs, no removeNode/detach).
  - Shared with a System detach() hook; CONF-VIEWNAV cluster.
- **BIND-07** [major/CLOSED] — §23.3.1: jump=FALSE not honored on bind.
  - CONF-VIEWNAV cluster.
- **BIND-08** [major/CLOSED] — §23.3.1: Per-viewpoint stored relative transform on push-down not captured/restored.
  - CONF-VIEWNAV cluster.
- **CONF-NAV-COLLISION** [major/CLOSED] — §23.2.4, 23.3.2: WALK mode + Collision/CollisionSensor (avatar-volume collision) not implemented.
  - Closed for navigation: NavigationSystem implements WALK (horizontal motion, gravity, terrain following at avatarSize[1], step height avatarSize[2]) and collision-checks FLY/WALK moves via PickSystem::castCollidable (collision_test). The rigid-body CollisionSensor (§37) is a physics concern tracked under CONF-RBP*, not avatar collision.
- **COL-2** [major/CLOSED] — §23.4.2: Collision.proxy geometry must NOT be emitted as a visible render item (collision-only geometry).
  - Extraction fix — skip the proxy field in SceneExtractor; independent of the collision subsystem.
- **COL-3** [major/CLOSED] — §23.4.2: Collision.enabled=FALSE must propagate through the descendant subtree to gate collision (overriding nested enabled=TRUE).
  - PickSystem::castCollidable skips the whole subtree of a disabled Collision, nested enabled Collision nodes included (collision_test case 2).
- **SENSOR-SWITCH** [major/CLOSED] — §22.4, 22.4.3: Environmental sensors in non-selected Switch children / inactive LOD levels are still ticked (active) instead of treated as removed from the transformation hierarchy.
  - view_dependent_test.cpp: Sensors under unselected Switch and LOD branches remain inactive.
- **ENC-VRML97-WRITE** [major/FIXED] — §ISO/IEC 14772-1 §6 and Annex A: VRML97 export preserves representable scene data and reports omissions.
  - vrml97_writer_test.cpp covers built-in defaults, string syntax, numeric narrowing, typed ROUTE and IS endpoints, prototype interfaces, child positions, resource URLs, and omission diagnostics. x3d_cli_test covers .wrl inference, explicit format selection, and output errors.
- **AUD-NAV-1** [major/CLOSED] — §23.3.1: A Viewpoint's dedicated NavigationInfo is not unbound when the Viewpoint is unbound.
  - ViewpointBindSystem now sends set_bind FALSE to a Viewpoint's dedicated NavigationInfo when its parent is unbound. Covered by viewpoint_unbinds_its_navigation_info.
- **AUD-NAV-3** [major/CLOSED] — §23.4.4: EXPLORE navigation was unrecognized and fell back to EXAMINE: no Ctrl-drag zoom, Alt-drag pan or Shift-click point of rotation, and Shift did not override pointing-device sensors.
  - NavigationSystem implements EXPLORE; PointerState carries Shift/Ctrl/Alt and X3DExecutionContext::pointerReservedForNavigation keeps PointingSensorSystem and AnchorSystem off the pointer while Shift is held in EXPLORE. Tests: navigation_gestures_test EXPLORE Ctrl and Alt drags; EXPLORE Shift click over a TouchSensor.
- **AUD-NAV-4** [major/CLOSED] — §23.4.6: Viewpoint.viewAll was ignored: binding a viewpoint with viewAll TRUE did not frame the scene or set centerOfRotation.
  - NavigationSystem frames the union of the scene roots' world bounds on bind with viewAll TRUE and on a FALSE to TRUE change, setting centerOfRotation; OrthoViewpoint gets fieldOfView. Tests: navigation_gestures_test Viewpoint.viewAll field; OrthoViewpoint viewAll.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **JSON-EMPTY-NUMERIC-MF** [major/FIXED] — §ISO/IEC 19775-1, 5.1; ISO/IEC 19776-1, 5.1.2: JSON writer retains empty numeric multi-fields that differ from their node defaults.
- **NESTED-SENSOR-LOD-WORLD** [major/FIXED] — §ISO/IEC 19775-1 22.4.5, 23.4.3: A TransformSensor or LOD under a Transform now uses that Transform's world matrix; before, the first-path world lookup returned identity for non-Transform nodes, so a nested sensor box and LOD distance ignored every ancestor transform, and the sensor box also ignored its own frame's scale.
  - TransformSystem::worldTransform falls back to the nearest Transform ancestor. Tests: view_dependent_test testTransformSensorBoxScalesWithParent and testLodUnderTranslatedTransform.
- **LOD-1** [minor/CLOSED] — §23.4.3: When children.size() < range.size()+1, level_changed must report the index of the child actually rendered (clamp), not the raw range bin.
- **LOD-DELTA-1** [minor/FIXED] — §23.4.3: LOD active-level changes were invisible to the incremental delta() channel — the rendered level is computed from the camera, not a settable field, so it never reaches classifyDirty. Incremental consumers (the OpenGL PoC) stayed on the stale level while full-snapshot consumers (cpuraster, which re-extracts every frame) swapped.
  - scene_extractor_view_delta_test.cpp: LOD selection is evaluated per placement and Billboard motion preserves shared meshes.
- **BIND-09** [minor/CLOSED] — §23.3.1: Pop (unbind/delete) does not apply the §23.3.1 r6.3 un-jump (next viewpoint keeps its stored relative transform); ViewpointBindSystem treats a pop like a fresh jump bind.
  - Fixed in 1d995c7 — BindTransition side-channel (None/Push/Pop) from BindingSystem to ViewpointBindSystem; Pop branch in onBind preserves the stored offset instead of resetting. 3 tests in viewpoint_bind_test.cpp.
- **NAV-SMALL-ROTATION** [minor/FIXED] — §ISO/IEC 19775-1 §23.2.3: Matrix-to-rotation conversion lost small camera rotations through an unnormalized quaternion.
  - rotationFromMatrix normalizes the Shepperd quaternion; mat4_test.cpp checks transformed basis vectors within 1e-6 for signed small-angle sweeps and ordinary rotations.
- **FOV-TYPE** [minor/CLOSED] — §23.4.5, 42.4.2: fieldOfView is the same 4-tuple but typed MFFloat (OrthoViewpoint) vs SFVec4f (TextureProjectorParallel); OrthoViewpoint arity/ordering unvalidated.
  - range_warnings_test.cpp: OrthoViewpoint retains MFFloat storage and validates four ordered extents.
- **AUD-NAV-2** [minor/CLOSED] — §23.4.4: TELEPORT (and zero-duration) transitions never emit transitionComplete.
  - ViewpointBindSystem now emits transitionComplete for TELEPORT and zero-duration camera transitions. Covered by teleport_transition_signals_complete and zero_duration_transition_signals_complete.
- **EXTRACT-VISIBILITY-HINT-DELTA** [minor/FIXED]: Optional RenderItem origin-distance visibility hints stayed stale after view, limit and placement changes.
  - scene_extractor_visibility_delta_test.cpp: Changed per-placement visibility hints use remove-before-add replacement while unchanged hints preserve meshes.
- **NAV-VIEWPOINT-CLIP-DISTANCES** [minor/FIXED] — §23.3.1: The camera feed ignored the bound viewpoint's nearDistance and farDistance; positive values set the clipping planes.
  - X3DExecutionContext::cameraOf copies positive nearDistance and farDistance into CameraDesc nearPlane and farPlane. Tests: tests/scenes/Navigation/active-rebind-preserves-offset.
- **LOD-DISTANCE-RANGE** [low/FIXED] — §ISO/IEC 19775-1 §23.4.3: LOD level selection stays correct for viewer distances whose float square overflows (past about 1.8e19).
  - lodDistance() in runtime/scene/LODSelection.hpp squares in double; the extractor, ViewDependentSystem and PickSystem share it. Test: view_dependent_test.cpp "LOD distance past the float-square range selects by real distance".
- **NAV-LOOKAT-SCALE** [low/CLOSED] — §23.4.4: LOOKAT framing distance mixes a world-space radius with a local-frame eye placement, so a non-uniformly-scaled ancestor Transform mis-sizes the framed object.
  - Fixed in af673bf — X3DExecutionContext::worldBounds now composes ancestor transforms via PickSystem::worldOf (was returning local AABB for non-Transform nodes). Test (6) in navigation_test.cpp asserts scaled framing distance.
- **NAV-FLY-ROLL** [low/CLOSED] — §23.4.4: FLY accumulates orientation incrementally (yaw-about-world-up + pitch-about-local-right), so a long mixed drag can introduce gradual horizon roll.
  - Fixed in 509631d — FLY orientation held as flyYaw_/flyPitch_ scalars; q = Rpitch*Ryaw reconstructed each step (roll-free by construction). Pitch clamped to ±(π/2−ε). Re-decomposes on mode/vp switch. 4 tests in navigation_test.cpp.

