# Rendering — conformance

_Generated. Levels 1,2,3,5 · 16 nodes · profiles: Interchange, Interactive, Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| ClipPlane | 5 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-CLIP, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| Color | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DColorNode, X3DGeometricPropertyNode |
| ColorRGBA | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DColorNode, X3DGeometricPropertyNode |
| Coordinate | 1 | ✓ | — | — | CONTAINERFIELD-FALSEPOS, DELTA-HOST-WRITES, DELTA-SWEPT-TRAJECTORY, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, VALIDATE-VALUE-SYNTAX | X3DCoordinateNode, X3DGeometricPropertyNode |
| CoordinateDouble | 1 | ✓ | — | — | GEO-2, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DCoordinateNode, X3DGeometricPropertyNode |
| IndexedLineSet | 1 | ✓ | ✓ | — | AUD-RND-1, AUD-RND-2, EVT-GEOMETRY-SET-INPUTS, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SEAM-LINEPOINT | X3DGeometryNode |
| IndexedTriangleFanSet | 3 | ✓ | ✓ | — | EVT-GEOMETRY-SET-INPUTS, EXT-002, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-TANGENT | X3DComposedGeometryNode, X3DGeometryNode |
| IndexedTriangleSet | 3 | ✓ | ✓ | — | EVT-GEOMETRY-SET-INPUTS, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-TANGENT | X3DComposedGeometryNode, X3DGeometryNode |
| IndexedTriangleStripSet | 3 | ✓ | ✓ | — | EVT-GEOMETRY-SET-INPUTS, EXT-002, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-TANGENT | X3DComposedGeometryNode, X3DGeometryNode |
| LineSet | 1 | ✓ | ✓ | — | AUD-RND-1, AUD-RND-2, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode |
| Normal | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometricPropertyNode, X3DNormalNode |
| PointSet | 1 | ✓ | ✓ | — | AUD-RND-1, AUD-RND-2, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SEAM-LINEPOINT | X3DGeometryNode |
| Tangent | 5 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-BINDINGS, V41-TANGENT | X3DGeometricPropertyNode, X3DTangentNode |
| TriangleFanSet | 3 | ✓ | ✓ | — | EXT-002, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-TANGENT | X3DComposedGeometryNode, X3DGeometryNode |
| TriangleSet | 3 | ✓ | ✓ | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-TANGENT | X3DComposedGeometryNode, X3DGeometryNode |
| TriangleStripSet | 3 | ✓ | ✓ | — | EXT-002, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-TANGENT | X3DComposedGeometryNode, X3DGeometryNode |

## Findings

- **DELTA-HOST-WRITES** [major/FIXED] — §ISO/IEC 19775-1 §4.4.8.3: Field writes from the native host between ticks reach the render feed.
  - The tick incorporates pending field dirtiness before updating transforms and bounds. x3d_native_host_contract covers transform, material, geometry, skin pose and selection changes, and checks picking and bounds after translation. write_field_test.cpp covers field aliases, input filter rejections, outputOnly access and enum tokens.
- **EXT-002** [major/CLOSED] — §11.3.2, 11.4.13, 11.4.15: With colorPerVertex/normalPerVertex=FALSE, fan/strip sets index color/normal per TRIANGLE (faceNo++ per triangle) instead of per fan/strip — wrong colors/normals when a fan/strip has >1 triangle.
  - Increment faceNo per fan/strip primitive (per fanCount/stripCount entry, per -1 run for indexed), not per emitted triangle.
- **REQ-CLIP** [major/FIXED] — §11.4.1; F.5: ClipPlane equations and enabled state reached extraction and the CPU reference rasterizer, but the GL poc_renderer ignored planes.
  - scene_extractor_clip_test.cpp, clip_plane_gl_test.py: Scoped clip planes reach world-space descriptors and the reference renderer paths.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-SWEPT-TRAJECTORY** [major/FIXED] — §ISO/IEC 19775-1 27.4: Swept-surface deltas include the trajectory control-point dependency.
- **EVT-GEOMETRY-SET-INPUTS** [major/FIXED] — §4.4.2.2, 13.3.4, 13.3.5, 13.3.6: An event to an inputOnly set_xxx field that stands beside an initializeOnly xxx field (Extrusion set_spine, ElevationGrid set_height, IndexedFaceSet set_coordIndex and 15 more) changed nothing.
  - The generated setter of such an input stores nothing. EventCascade::deliver now writes the value to the initializeOnly field of the same type and reports that field to the cascade observer, so the mesh is rebuilt (replaceInitialValue in X3DEventCascade.hpp). Tests: events_misc_test.cpp "set_ input replaces its initializeOnly field", tests/scenes/Geometry3D/extrusion and elevation-grid.
- **CONTAINERFIELD-FALSEPOS** [minor/CLOSED] — §ISO 19776-1 (containerField): CONTAINERFIELD_MISMATCH warns whenever containerField != the child's own default, false-positiving on legal non-default overrides (e.g. <NurbsCurve><Coordinate containerField='controlPoint'/></NurbsCurve>).
  - Closed by resolving whether the explicit containerField names an SF/MFNode field on the PARENT that accepts the child's type (manifest acceptableNodeTypes) before warning; only a field that exists on neither side is flagged. Regression: tests/conformance/test_validate.py (test_legal_containerfield_override_not_flagged, test_containerfield_naming_no_parent_field_still_flagged).
- **AUD-RND-1** [minor/CLOSED] — §11.2.2.5: Authored normals on points/lines are dropped, so they can never be lit.
  - Line and point meshes retain authored normals, and both example renderers light them. Covered by line_and_point_normals_enable_lighting and linepoint_style_test.
- **AUD-RND-2** [minor/CLOSED] — §11.2.2.5: Unlit points/lines take the Material's diffuse colour instead of emissiveColor.
  - MaterialDesc exposes unlitGeometryRGBA, which both example renderers use for normal-less lines and points. Covered by unlit_line_set_material_uses_emissive_color.
- **V41-TANGENT** [minor/FIXED] — §ISO/IEC 19775-1 v4.1 11.4.13 Tangent: Authored Tangent vectors parsed and round-tripped but were not carried into extracted meshes or glTF TANGENT attributes.
  - MeshData::tangents carries the authored Tangent per expanded corner, picked with normalIndex/normalPerVertex (the Normal node's order and count, 11.4.13); a corner without a tangent drops the stream. deformedMesh skins tangents through the palette; glTF export writes TANGENT (unit xyz, w +-1) beside NORMAL. Tangents are never generated. Tests: x3d_extract_tests mesh_builder_attributes_test, scene_extractor_hanim_test, gltf_writer_test.

