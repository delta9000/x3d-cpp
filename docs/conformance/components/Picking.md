# Picking — conformance

_Generated. Levels 1,2,3 · 5 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| LinePickSensor | 1 | ✓ | — | ◑ | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PICK-LINE-COPLANAR, PICK-NEXT-FRAME, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DPickSensorNode, X3DSensorNode |
| PickableGroup | 1 | ✓ | — | — | GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, UOM-PICKABLEGROUP-OBJECTTYPE | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DPickableObject |
| PointPickSensor | 1 | ✓ | — | ◑ | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PICK-NEXT-FRAME, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DPickSensorNode, X3DSensorNode |
| PrimitivePickSensor | 2 | ✓ | — | ◑ | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PICK-NEXT-FRAME, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DPickSensorNode, X3DSensorNode |
| VolumePickSensor | 3 | ✓ | — | ◑ | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PICK-NEXT-FRAME, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DPickSensorNode, X3DSensorNode |

## Findings

- **UOM-PICKABLEGROUP-OBJECTTYPE** [minor/OPEN] — §38.3.2 X3DPickableObject, 38.4.3 PickableGroup: The UOM lists PickableGroup.objectType as inherited from X3DPickableObject, whose UOM declaration lacks it, so the bindings have no objectType field and the writers drop an authored value.
  - The same UOM inconsistency gave RenderedTexture no isActive; that one is a cited FIELD_ADDITIONS record (an inherited field whose declaring type omits it becomes the node's own). PickableGroup.objectType needs the same record, but it exists since X3D 3.2 and the committed 3.x manifests come from UOMs with the same gap, so its `since` version has to be corrected with it.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **PICK-NEXT-FRAME** [major/FIXED] — §38.2.2: Pick sensors reported intersections in the same tick that moved the probe; 38.2.2 reports at the start of the next frame what the previous frame set up.
  - PickSensorSystem evaluates in System::beginTick, which runs before the tick's input events. Tests: tests/scenes/Picking/next-frame-notification-enables-peer.
- **CONF-PICKSENSOR** [minor/FIXED] — §38: Pick-sensor nodes (Line/Point/Primitive/Volume) don't run the pick engine against pickingGeometry/pickTarget.
  - PickSensorSystem drives all four sensors with BOUNDS and GEOMETRY tests, sortOrder, and PickableGroup objectType/matchCriterion/pickable filtering (pick_sensor_component_test).
- **PICK-LINE-COPLANAR** [minor/FIXED] — §38.4.1: A LinePickSensor segment lying in the plane of a polygon picked nothing; 38.4.1 reports the polygon edges it crosses, or its start when it lies inside.
  - PickSensorSystem::segmentHits clips a coplanar segment against each coplanar triangle, merges the intervals and reports their interior ends, or the start when one interval spans the segment. Tests: tests/scenes/Picking/coplanar-boundary-and-local-hit-coordinates.

