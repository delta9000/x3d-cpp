# NURBS — conformance

_Generated. Levels 1,2,3,4 · 13 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| Contour2D | 4 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS |  |
| ContourPolyline2D | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DNurbsControlCurveNode |
| NurbsCurve | 1 | ✓ | ✓ | — | CONTAINERFIELD-FALSEPOS, DELTA-SWEPT-TRAJECTORY, META-EXTENDED-ATTRIBUTES-WRITE, NRB-1, NRB-4, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode, X3DParametricGeometryNode |
| NurbsCurve2D | 3 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DNurbsControlCurveNode |
| NurbsOrientationInterpolator | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, NRB-2, NURBS-INTERP-KNOT-PARAMETER, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| NurbsPatchSurface | 1 | ✓ | ✓ | — | META-EXTENDED-ATTRIBUTES-WRITE, NRB-1, NRB-4, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode, X3DNurbsSurfaceGeometryNode, X3DParametricGeometryNode |
| NurbsPositionInterpolator | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, NRB-2, NURBS-INTERP-KNOT-PARAMETER, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| NurbsSet | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, NURBS-SET-BBOXDISPLAY, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode |
| NurbsSurfaceInterpolator | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, NRB-2, NURBS-INTERP-KNOT-PARAMETER, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode |
| NurbsSweptSurface | 3 | ✓ | ✓ | — | DELTA-SWEPT-TRAJECTORY, META-EXTENDED-ATTRIBUTES-WRITE, NRB-3, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode, X3DParametricGeometryNode |
| NurbsSwungSurface | 3 | ✓ | ✓ | — | META-EXTENDED-ATTRIBUTES-WRITE, NRB-3, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode, X3DParametricGeometryNode |
| NurbsTextureCoordinate | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS |  |
| NurbsTrimmedSurface | 4 | ✓ | ✓ | — | META-EXTENDED-ATTRIBUTES-WRITE, NRB-3, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DGeometryNode, X3DNurbsSurfaceGeometryNode, X3DParametricGeometryNode |

## Findings

- **NRB-1** [major/FIXED `5ddbe5d`] — §27.4: NurbsCurve extracts as line segments and NurbsPatchSurface as triangles.
  - Both use rational spline evaluation. Patch normals come from the surface derivatives.
- **NRB-3** [major/FIXED] — §27.2.5, 27.4.10, 27.4.11, 27.4.13: NurbsSweptSurface, NurbsSwungSurface, and NurbsTrimmedSurface extract as triangle meshes.
  - Trimmed surfaces retain the region bounded by oriented Contour2D segments. Curved trims use sampled chords. Picking uses the retained triangles and their texture coordinates.
- **NRB-2** [major/CLOSED] — §27.4.5: NURBS interpolator set_fraction handlers are dead — value_changed never emitted.
  - Registered event systems for all three NURBS interpolators reuse runtime/extract/NurbsEval.hpp for rational curve and surface evaluation; tangent orientation follows increasing knot direction. Covered by interpolator_conformance_test (linear curve, rational quarter circle/tangent, bilinear surface, degenerate input).
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-SWEPT-TRAJECTORY** [major/FIXED] — §ISO/IEC 19775-1 27.4: Swept-surface deltas include the trajectory control-point dependency.
- **NURBS-INTERP-KNOT-PARAMETER** [major/FIXED] — §27.4.7: NURBS interpolators treated set_fraction as a fraction of the knot domain; 27.4.7 uses it as the curve parameter, so knots in [0,2] and fraction 1 give half the curve.
  - nurbs::evalCurveAt evaluates at the knot parameter clamped to the valid domain; the orientation tangent and the surface interpolator's u and v use the same parameters, and glTF export samples them. Tests: interpolator_conformance_test.cpp, tests/scenes/NURBS/fractions-use-the-knot-domain-without-normalizing.
- **NRB-4** [minor/FIXED] — §27.3: NURBS controlPoint weight convention now defaults to premultiplied (matching the whole shipping ecosystem), with an opt-in Euclidean/textbook mode.
  - nurbs_eval_test.cpp: NURBS evaluation supports explicit Premultiplied and Euclidean weight modes, defaulting to Premultiplied.
- **CONTAINERFIELD-FALSEPOS** [minor/CLOSED] — §ISO 19776-1 (containerField): CONTAINERFIELD_MISMATCH warns whenever containerField != the child's own default, false-positiving on legal non-default overrides (e.g. <NurbsCurve><Coordinate containerField='controlPoint'/></NurbsCurve>).
  - Closed by resolving whether the explicit containerField names an SF/MFNode field on the PARENT that accepts the child's type (manifest acceptableNodeTypes) before warning; only a field that exists on neither side is flagged. Regression: tests/conformance/test_validate.py (test_legal_containerfield_override_not_flagged, test_containerfield_naming_no_parent_field_still_flagged).
- **NURBS-SET-BBOXDISPLAY** [minor/FIXED] — §27.4.8: NurbsSet.bboxDisplay defaults to TRUE, as the node signature in 27.4.8 declares.
  - The 4.1 UOM gives NurbsSet X3DBoundedObject's default FALSE (10.3.1); the ERRATA overlay (src/x3d_cpp_gen/conformance/errata.py) records the deviation and sets the default to TRUE in the loaded 4.1 manifest and the generated bindings (the NurbsSet constructor sets it). Tests: tests/conformance/test_errata.py and tests/scenes/NURBS/nurbs-set.

