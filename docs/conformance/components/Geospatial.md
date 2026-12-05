# Geospatial — conformance

_Generated. Levels 1,2 · 11 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| GeoCoordinate | 1 | ✓ | — | — | DELTA-GEOORIGIN, GEO-2, GEO-AUDIT-3, GEO-GEOID-DEFAULT, GEOSYSTEM, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DCoordinateNode, X3DGeometricPropertyNode |
| GeoElevationGrid | 1 | ✓ | ✓ | — | DELTA-GEOORIGIN, EVT-GEOMETRY-SET-INPUTS, EXT-001, EXT-003, GEO-2, GEO-AUDIT-1, GEO-AUDIT-3, GEO-GEOID-DEFAULT, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode |
| GeoLOD | 1 | ✓ | — | — | GEO-AUDIT-3, GEO-GEOID-DEFAULT, GEOLOD-1, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-AUTHOR-FIELD-OWNERSHIP, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode |
| GeoLocation | 1 | ✓ | — | — | DELTA-GEOORIGIN, GEO-AUDIT-3, GEO-GEOID-DEFAULT, GEOSYSTEM, GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| GeoMetadata | 1 | ✓ | — | — | GEO-AUDIT-2, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DInfoNode, X3DUrlObject |
| GeoOrigin | 1 | ✓ | — | — | DELTA-GEOORIGIN, GEO-AUDIT-3, GEO-GEOID-DEFAULT, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS |  |
| GeoPositionInterpolator | 1 | ✓ | — | ? | CONF-GEO, GEO-AUDIT-3, GEO-GEOID-DEFAULT, INTERP-02, META-EXTENDED-ATTRIBUTES-WRITE, PIV-1, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DInterpolatorNode |
| GeoProximitySensor | 2 | ✓ | — | ? | CONF-GEO, ENV-02, ENV-03, GEO-AUDIT-3, GEO-AUDIT-5, GEO-AUDIT-6, GEO-GEOID-DEFAULT, GEOSYSTEM, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DEnvironmentalSensorNode, X3DSensorNode |
| GeoTouchSensor | 1 | ✓ | — | ? | GEO-AUDIT-3, GEO-GEOID-DEFAULT, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, TSN-1, TSN-2 | X3DChildNode, X3DPointingDeviceSensorNode, X3DSensorNode, X3DTouchSensorNode |
| GeoTransform | 2 | ✓ | — | — | DELTA-GEOORIGIN, GEO-AUDIT-3, GEO-GEOID-DEFAULT, GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| GeoViewpoint | 1 | ✓ | — | ? | BIND-01, BIND-02, BIND-03, BIND-04, BIND-05, BIND-06, BIND-07, BIND-08, BIND-09, GEO-1, GEO-3, GEO-AUDIT-3, GEO-AUDIT-4, GEO-AUDIT-5, GEO-GEOID-DEFAULT, GEOSYSTEM, GLTF-GEOVIEWPOINT, META-EXTENDED-ATTRIBUTES-WRITE, NAV-FLY-ROLL, NAV-SMALL-ROTATION, NAV-VIEWPOINT-CLIP-DISTANCES, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBindableNode, X3DChildNode, X3DViewpointNode |

## Findings

- **BIND-01** [critical/CLOSED] — §23.2.3: Navigation writes back into authored position/orientation — corrupts authored values, breaks retainUserOffsets and ROUTE/Script readers (CAVE-critical).
  - CONF-VIEWNAV — needs a user-offset-state design (authored pose vs accumulated offset) before fixing BIND-01..08 as one cluster.
- **BIND-02** [critical/CLOSED] — §23.3.1: Viewpoint.navigationInfo field ignored — bound viewpoint never dispatches set_bind to its NavigationInfo.
  - CONF-VIEWNAV cluster.
- **TSN-1** [critical/CLOSED] — §25.3.9: GeoTouchSensor is never resolved in the pointing-device cycle (PointingSensorSystem hard-checks nodeTypeName()=="TouchSensor") — receives no pointer events.
  - Fixed: PointingSensorSystem resolves GeoTouchSensor through the TouchSensor hover/grab/release path.
- **TSN-2** [critical/CLOSED] — §25.3.9: hitGeoCoord_changed (geodetic intersection via geoSystem/geoOrigin) has no implementation.
  - Fixed: hitGeoCoord_changed converts the world hit through GeoNodes::fromWorld, alongside TouchSensor outputs; covered by a box pick regression.
- **GEO-AUDIT-5** [critical/CLOSED] — §22.4.1, 25.3.8: GeoProximitySensor read GeoViewpoint.centerOfRotation as SFVec3f and crashed in debug.
  - ViewDependentSystem reads SFVec3d and converts it with geo::toWorld before parent and sensor transforms. Regression: GeoProximitySensor reports GeoViewpoint geographic centerOfRotation.
- **NATIVE-AUTHOR-FIELD-OWNERSHIP** [critical/FIXED] — §4.4.4; 9.2; 29.2 (native ownership and host integration): Scene and declaration owners replace process-global author-field storage and clone factory configuration.
  - scene_author_field_ownership_test.cpp: Fresh scenes own separate author stores while deliberate graph copies and retained children preserve their intended entry identities.
- **INTERP-02** [major/CLOSED] — §19.3.1: Empty key must emit no events; added a live empty-key guard to all interpolator Systems.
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
- **ENV-02** [major/CLOSED] — §25.3.8: GeoProximitySensor has no System and no geoCoord_changed.
  - Fixed: ViewDependentSystem evaluates the tangent box at geoCenter through active paths, emits the ProximitySensor edge and pose outputs, and pairs position_changed with geoCoord_changed via fromWorld. Includes DEF/USE union and disable behavior. Covered by view_dependent_test.
- **GEOLOD-1** [major/CLOSED] — §25.3.4: GeoLOD selects and displays URL tiles by range.
  - Closed 2026-09-27: InlineRuntimeSystem resolves rootUrl when rootNode is empty, waits for all specified child URLs, switches children and level_changed with the displayed set, and unloads child tiles on exit. The extractor walks only that set. Covered by GeoLOD URL tiles wait, switch, unload, and recurse.
- **GEO-1** [major/CLOSED] — §25.3.11: GeoViewpoint.position silently reads as zero (SFVec3d/SFVec3f type mismatch).
  - Closed 2026-09-27: GeoViewpoint.position converts through geo::tangentFrameOf in X3DExecutionContext and NavigationSystem; orientation is relative to local east/up/south. centerOfRotation converts with geo::toWorld, and navigation speed tracks elevation/10 times speedFactor. Regressions: geospatial transforms and viewpoint, GeoViewpoint navigation speed. Earlier SFVec3d type mismatch coverage remains.
- **GEO-AUDIT-1** [major/CLOSED] — §25.3.2: GeoElevationGrid added geoGridOrigin altitude to absolute height samples.
  - gridCoordinate now uses each scaled height as the absolute elevation; mesh and bounds share that conversion. Regression: GeoElevationGrid heights are absolute elevations regardless of geoGridOrigin altitude.
- **GEO-AUDIT-2** [major/CLOSED] — §25.3.5: GeoMetadata.data references were rendered as scene content.
  - SceneExtractor skips GeoMetadata.data and nonvisual metadata fields, including MetadataSet.value. Regression: GeoMetadata data references do not create render items.
- **GEO-AUDIT-4** [major/CLOSED] — §23.4.4, 25.3.11: LOOKAT wrote a Cartesian SFVec3f to GeoViewpoint.centerOfRotation.
  - NavigationSystem converts the picked pivot with geo::fromWorld and writes SFVec3d. Regression: GeoViewpoint LOOKAT updates geographic centerOfRotation. This completes the GeoViewpoint centerOfRotation path after GEO-1.
- **GEO-AUDIT-6** [major/CLOSED] — §25.3.8: GeoProximitySensor.geoCoord_changed dropped the sensor ancestor transform.
  - geo_projection_test.cpp: Geospatial sensor conversions use the same local-frame convention as geospatial geometry.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-GEOORIGIN** [major/FIXED] — §ISO/IEC 19775-1 25.2.3, 25.3.1, 25.3.2, 25.3.3, 25.3.10: GeoOrigin edits refresh dependent geographic placements and meshes.
- **EVT-GEOMETRY-SET-INPUTS** [major/FIXED] — §4.4.2.2, 13.3.4, 13.3.5, 13.3.6: An event to an inputOnly set_xxx field that stands beside an initializeOnly xxx field (Extrusion set_spine, ElevationGrid set_height, IndexedFaceSet set_coordIndex and 15 more) changed nothing.
  - The generated setter of such an input stores nothing. EventCascade::deliver now writes the value to the initializeOnly field of the same type and reports that field to the cascade observer, so the mesh is rebuilt (replaceInitialValue in X3DEventCascade.hpp). Tests: events_misc_test.cpp "set_ input replaces its initializeOnly field", tests/scenes/Geometry3D/extrusion and elevation-grid.
- **ENV-03** [minor/CLOSED] — §22.4.1: centerOfRotation_changed never emitted.
  - ProximitySensor and GeoProximitySensor emit centerOfRotation_changed (bound Viewpoint's centerOfRotation in the sensor's frame) under LOOKAT, change-gated.
- **PIV-1** [minor/CLOSED] — §—: attachInterpolators enrolls scene nodes using the makeInterpolatorSystems factory; the unused add-only registration helper was removed.
- **CONF-GEO** [minor/CLOSED] — §25: Geospatial behavioral nodes have no System (geo-coordinate projection prerequisite missing).
  - Fixed: GeoPositionInterpolator interpolates authored coordinates in geoSystem before toWorld, while GeoProximitySensor uses the tangent frame and fromWorld. GeoTouchSensor is tracked by TSN-1/2.
- **BIND-09** [minor/CLOSED] — §23.3.1: Pop (unbind/delete) does not apply the §23.3.1 r6.3 un-jump (next viewpoint keeps its stored relative transform); ViewpointBindSystem treats a pop like a fresh jump bind.
  - Fixed in 1d995c7 — BindTransition side-channel (None/Push/Pop) from BindingSystem to ViewpointBindSystem; Pop branch in onBind preserves the stored offset instead of resetting. 3 tests in viewpoint_bind_test.cpp.
- **NAV-SMALL-ROTATION** [minor/FIXED] — §ISO/IEC 19775-1 §23.2.3: Matrix-to-rotation conversion lost small camera rotations through an unnormalized quaternion.
  - rotationFromMatrix normalizes the Shepperd quaternion; mat4_test.cpp checks transformed basis vectors within 1e-6 for signed small-angle sweeps and ordinary rotations.
- **GEO-3** [minor/CLOSED] — §25.3.11: GeoViewpoint scales navigation avatarSize and visibilityLimit with elevation.
  - Closed: NavigationSystem multiplies the bound NavigationInfo avatarSize, and a finite visibilityLimit, by max(1, elevation / 10) while a GeoViewpoint is bound (ADR-0054); an unlimited limit (0) stays unlimited and the authored values are restored when another viewpoint binds. Tests: GeoViewpoint scales avatar and visibility with elevation; GeoViewpoint keeps an unlimited visibilityLimit unlimited.
- **GEO-2** [minor/CLOSED] — §25.3.1: Geo double-precision geometry reads dropped silently (MFVec3d/SFDouble/MFDouble as float).
  - Closed 2026-09-27: GeoCoordinate MFVec3d points now convert in one list through geo::toWorld for mesh and bounds; CoordinateDouble remains Cartesian. GeoElevationGrid lattice, elevation, authored tangent normals, and bounds convert through GeoNodes. Earlier type mismatch coverage remains. Regressions: mesh_builder_geospatial_test.cpp and geometry_bounds_test.cpp.
- **GEOSYSTEM** [minor/CLOSED] — §25.2.3: geoSystem stored unchecked; non-conforming token N (83 Squaw*.x3d) kept silently with no conformance warning.
  - range_warnings_test.cpp: Invalid geoSystem tokens produce warnings while preserving the authored value.
- **GEO-AUDIT-3** [minor/CLOSED] — §25.2.3, 25.2.4: geoSystem validation rejected valid ellipsoid and ordering tokens and omitted nodes.
  - Validation now runs on every geoSystem field and reuses parseGeoSystem and ellipsoidByCode; it accepts AA, ordering tokens, GDC/GCC, and WGS84 while retaining warnings for unknown tokens, N, and bad UTM zones. Regression: geoSystem validation accepts spec tokens on every geospatial node. This completes GEOSYSTEM.
- **GEO-GEOID-DEFAULT** [minor/CLOSED] — §25.2.3: Default backend has no geoid model, so WGS84 heights are converted as ellipsoidal.
  - tinygeoid_geoid_test.cpp: A host-supplied tinygeoid grid adds WGS84 geoid undulation to the built-in projection.
- **GLTF-GEOVIEWPOINT** [minor/FIXED] — §25.3.11: GLB cameras carry a GeoViewpoint's Cartesian pose and perspective projection.
  - The exporter uses the same geoSystem, GeoOrigin and tangent frame as the runtime camera. Import emits a Cartesian Viewpoint. Evidence: gltf_writer_test.cpp and roundtrip_test.cpp.
- **NAV-FLY-ROLL** [low/CLOSED] — §23.4.4: FLY accumulates orientation incrementally (yaw-about-world-up + pitch-about-local-right), so a long mixed drag can introduce gradual horizon roll.
  - Fixed in 509631d — FLY orientation held as flyYaw_/flyPitch_ scalars; q = Rpitch*Ryaw reconstructed each step (roll-free by construction). Pitch clamped to ±(π/2−ε). Re-decomposes on mode/vp switch. 4 tests in navigation_test.cpp.

