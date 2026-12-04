# HAnim — conformance

_Generated. Levels 1,2 · 7 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| HAnimDisplacer | 1 | ✓ | — | — | DELTA-SKIN-BINDING, HAN-2, HAN-AUDIT-2, HANIM-DISP, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-HANIM-HUMANOID-DISPLACERS, V41-HANIM-SITE-COORD | X3DGeometricPropertyNode |
| HAnimHumanoid | 1 | ✓ | — | — | DELTA-SHARED-HUMANOID, DELTA-SITE-POSE, DELTA-SKIN-BINDING, HAN-1, HAN-AUDIT-1, HAN-AUDIT-4, HANIM-BVH, HANIM-GLTF-IDENTITY, HANIM-IMPORT-NAMES, HANIM-NAMES, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, V41-HANIM-CHILDREN, V41-HANIM-HUMANOID-DISPLACERS | X3DBoundedObject, X3DChildNode |
| HAnimJoint | 1 | ✓ | — | — | DELTA-HOST-WRITES, DELTA-SITE-POSE, DELTA-SKIN-BINDING, GRP-ADDCHILDREN, HAN-1, HAN-AUDIT-1, HANIM-BVH, HANIM-GLTF-IDENTITY, HANIM-IMPORT-NAMES, HANIM-LIMITS, HANIM-NAMES, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| HAnimMotion | 2 | ✓ | — | — | HAN-3, HAN-AUDIT-4, HANIM-BVH, HANIM-NAMES, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-CALLBACK-RETIREMENT, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| HAnimPose | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, V41-BINDINGS, V41-HANIM-POSE | X3DChildNode |
| HAnimSegment | 1 | ✓ | — | — | GRP-ADDCHILDREN, HAN-AUDIT-2, HANIM-DISP, HANIM-NAMES, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode |
| HAnimSite | 1 | ✓ | — | — | DELTA-SITE-POSE, GRP-ADDCHILDREN, HAN-AUDIT-3, HANIM-BVH, HANIM-NAMES, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, V41-HANIM-SITE-COORD | X3DBoundedObject, X3DChildNode, X3DGroupingNode |

## Findings

- **NATIVE-CALLBACK-RETIREMENT** [critical/FIXED] — §4.4.3 (execution-context integration lifetime): Native runtime callbacks retained by nodes are revoked before their activation or behavior state is destroyed.
  - runtime_callback_retirement_test.cpp: Native callback leases retire before owner state and reject retained callbacks after retirement.
- **DELTA-HOST-WRITES** [major/FIXED] — §ISO/IEC 19775-1 §4.4.8.3: Field writes from the native host between ticks reach the render feed.
  - The tick incorporates pending field dirtiness before updating transforms and bounds. x3d_native_host_contract covers transform, material, geometry, skin pose and selection changes, and checks picking and bounds after translation. write_field_test.cpp covers field aliases, input filter rejections, outputOnly access and enum tokens.
- **HAN-1** [major/FIXED] — §26.3.2, 26.3.3: HAnim skins deform with the skeleton (ADR-0055).
  - hanim_skin_test.cpp, scene_extractor_hanim_test.cpp: Skin bindings retain uncapped normalized influences and extraction separates binding from pose changes.
- **HAN-2** [major/FIXED] — §26.3.1: HAnimDisplacer morphs Joint skins and Segment meshes with live weights.
  - hanim_skin_test.cpp, scene_extractor_hanim_test.cpp: Joint weights update skin poses while Segment displacement rebuilds the affected mesh.
- **HAN-3** [major/FIXED] — §26.3.4: HAnimMotion plays frame-major channels through the event context.
  - HAnimMotionSystem drives referenced motions, honours enable gates, frame controls and channel masks, and emits frameCount/cycleTime/elapsedTime. Synthetic regression tests cover two joints, Euler order, stepping, looping, gating and ignored groups. (2026-09-27)
- **HANIM-BVH** [major/FIXED] — §26.3.2, 26.3.3, 26.3.4, 26.3.6: BVH import emits a humanoid skeleton and one HAnimMotion.
  - Offsets and position channels use metres. Each motion row supplies one frame in the declared channel order. bvh_source_test.cpp covers XML playback, endpoint placement, unit conversion and malformed captures.
- **HANIM-GLTF-IDENTITY** [major/FIXED] — §26.3.2, 26.3.3: glTF skin export and re-import preserve HAnim identity and joint count.
  - The marked skin frame carries humanoid identity and the joint-name map, including an empty palette of real joints. Import preserves oriented joint binds and unweighted vertices. gltf_writer_test.cpp checks the wire format, cgltf_source_test.cpp covers marker validation and roundtrip_test.cpp compares animated geometry.
- **HANIM-NAMES** [major/FIXED] — §26.3.2–26.3.6; ISO/IEC 19774-1:2019 Architecture hierarchy and feature points: HAnim validation reports nonstandard names, duplicate joint names, LOA gaps, and joint parent mismatches.
  - Hierarchy checks accept the owning humanoid’s name prefix. Motion groups with an ambiguous joint name consume their channels without moving a joint.
- **HANIM-LIMITS** [major/FIXED] — §26.3.3; ISO/IEC 19774-1:2019 Joint: Live joint transforms apply llimit and ulimit in the limitOrientation frame.
  - Skeleton placements determine world transforms and skin poses. Bounds leave the stored rotation, ROUTE payloads, and joint binding rotations intact. A 0..0 pair (the X3D default) leaves its axis free, so content that bounds one axis keeps the others unrestricted.
- **HANIM-IMPORT-NAMES** [major/FIXED] — §26.3.2–26.3.3; ISO/IEC 19774-1:2019 Architecture hierarchy and coordinate system: Opt-in skin import maps names to HAnim 2.0 joints and normalizes the humanoid rest frame.
  - Source names remain in description. Required joints must be unique and correctly placed for the importer to declare their LOA. A singular frame retains its source basis.
- **HAN-AUDIT-1** [major/FIXED] — §26.3.2; ISO/IEC 19774-1 6.2: jointBinding* values were treated as absolute; a child Joint's bind matrix omitted its parents'.
  - hanim_skin_test.cpp: Joint binding matrices compose each joint's binding TRS through its ancestors.
- **HAN-AUDIT-2** [major/FIXED] — §26.3.1, 26.3.5; ISO/IEC 19774-1 6.6: One geometry under two Segments sharing a Coordinate got one Segment's displacement, and delta() disagreed with fullSnapshot().
  - scene_extractor_hanim_test.cpp: Geometry shared by Segments receives displacement per placement's Segment.
- **HAN-AUDIT-3** [major/FIXED] — §26.3.6; ISO/IEC 19774-1 6.5: HAnimSite's center/rotation/scale/scaleOrientation/translation were ignored.
  - TransformSystem::isTransform omitted HAnimSite, so Site children (attachments, and cameras under Sites) were placed in the parent's frame. HAnimSite is now a transform-bearing node for propagation, dirty classification and extraction. Test: scene_extractor_hanim_test "HAnimSite transforms its child geometry". (2026-09-27)
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-SHARED-HUMANOID** [major/FIXED] — §ISO/IEC 19775-1 26.3.2: Scalar humanoid edits preserve every shared render placement.
- **DELTA-SKIN-BINDING** [major/FIXED] — §ISO/IEC 19775-1 26.3.1, 26.3.2, 26.3.3: Joint binding-frame and displacer payload edits invalidate cached skin bindings.
- **DELTA-SITE-POSE** [major/FIXED] — §ISO/IEC 19775-1 26.3.2, 26.3.3, 26.3.6: Motion of skeletal frames above joints publishes dependent skin-pose updates.
- **V41-HANIM-POSE** [major/FIXED] — §ISO/IEC 19775-1 v4.1 HAnim component: HAnimPose parsed and round-tripped but no system applied its joint poses to a humanoid.
  - HAnimPoseSystem runs the poses in HAnimHumanoid.children: pose joints drive skeleton joints by name (translation, rotation, scale); commencePose and set_startTime start a transitionDuration blend with isActive, set_fraction blends from the values at the first fraction, resetAllJoints restores the binding pose, enabled gates the inputs and loa filters joints by standard level of articulation. set_fraction is SFFloat through a UOM erratum (UOM SFTime, 4.1 draft SFFloat). Tests: runtime/events/tests/hanim_pose_test.cpp.
- **HAN-AUDIT-4** [minor/FIXED] — §26.3.2; ISO/IEC 19774-2 6.4: A Motion assigned to HAnimHumanoid.motions after load never played.
  - HAnimMotionSystem captured the motions list only at attach. It now re-syncs each tick when the [in,out] motions list changes, keeping the playback state of motions still referenced. Test: hanim_motion_test "HAnimHumanoid motions accepts a newly assigned Motion". (2026-09-27)
- **HANIM-DISP** [minor/FIXED] — §26.3.1, 26.3.5: Segment displacers deform the extracted Segment mesh; the authored Coordinate is unchanged.
  - ADR-0055 resolves the policy: displacement is applied to the mesh built for the Segment's coord, never written back into Coordinate.point, so no point_changed event is emitted (superseding the ADR-0032 mutation policy). The extractor passes the nearest enclosing HAnimSegment to the mesh builder. PickSystem builds meshes without a Segment and so picks against the undisplaced points. (2026-09-27)
- **V41-HANIM-CHILDREN** [minor/FIXED] — §ISO/IEC 19775-1 v4.1 HAnim component: HAnimHumanoid.children (4.1) parsed but nothing used it.
  - The 4.1 UOM types HAnimHumanoid.children [HAnimPose] (the HAnimPose default containerField), so it holds pose data, not scene content: the extractor correctly leaves it unrendered and HAnimPoseSystem runs the poses (V41-HANIM-POSE).
- **V41-HANIM-HUMANOID-DISPLACERS** [minor/FIXED] — §ISO/IEC 19775-1 v4.1 26.3.1 HAnimDisplacer, 26.3.2 HAnimHumanoid: X3D 4.1 lets HAnimDisplacer nodes sit in HAnimHumanoid.displacers, displacing skinCoord vertices directly.
  - compileBinding collects them with JointDisplacer::kHumanoid; deform adds their weighted offsets to the bind positions before skinning, so joints carry them like a glTF morph target (and glTF export writes them as morph targets with no bind-frame change). Weight edits are live pose state; coordIndex/displacements edits rebuild the binding. Tests: x3d_hanim_skin_tests hanim_skin_test.
- **V41-HANIM-SITE-COORD** [minor/FIXED] — §ISO/IEC 19775-1 v4.1 26.3.1 HAnimDisplacer, 26.3.6 HAnimSite: HAnimSite.coord and HAnimSite.displacers (new in 4.1) parsed and round-tripped, but nothing read the site's coord points or applied its displacers.
  - As for a Segment (26.3.1), a Site's displacers offset the points of its coord in a geometry under the Site that uses that coord (displaceCoordOwnerPoints, MeshBuildOptions::hanimCoordOwner); weight and displacement edits rebuild only those meshes, and glTF export writes Site displacer weight animation as morph targets. Tests: hanim_skin_test.cpp, scene_extractor_hanim_test.cpp.

