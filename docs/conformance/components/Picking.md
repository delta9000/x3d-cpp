# Picking — conformance

_Generated. Levels 1,2,3 · 5 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| LinePickSensor | 1 | ✓ | — | ? | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DChildNode, X3DPickSensorNode, X3DSensorNode |
| PickableGroup | 1 | ✓ | — | — | GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, UOM-PICKABLEGROUP-OBJECTTYPE | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DPickableObject |
| PointPickSensor | 1 | ✓ | — | ? | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DChildNode, X3DPickSensorNode, X3DSensorNode |
| PrimitivePickSensor | 2 | ✓ | — | ? | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DChildNode, X3DPickSensorNode, X3DSensorNode |
| VolumePickSensor | 3 | ✓ | — | ? | CONF-PICKSENSOR, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DChildNode, X3DPickSensorNode, X3DSensorNode |

## Findings

- **UOM-PICKABLEGROUP-OBJECTTYPE** [minor/OPEN] — §38.3.2 X3DPickableObject, 38.4.3 PickableGroup: The UOM lists PickableGroup.objectType as inherited from X3DPickableObject, whose UOM declaration lacks it, so the bindings have no objectType field and the writers drop an authored value.
  - The same UOM inconsistency gave RenderedTexture no isActive; that one is a cited FIELD_ADDITIONS record (an inherited field whose declaring type omits it becomes the node's own). PickableGroup.objectType needs the same record, but it exists since X3D 3.2 and the committed 3.x manifests come from UOMs with the same gap, so its `since` version has to be corrected with it.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **CONF-PICKSENSOR** [minor/FIXED] — §38: Pick-sensor nodes (Line/Point/Primitive/Volume) don't run the pick engine against pickingGeometry/pickTarget.
  - PickSensorSystem drives all four sensors with BOUNDS and GEOMETRY tests, sortOrder, and PickableGroup objectType/matchCriterion/pickable filtering (pick_sensor_component_test).

