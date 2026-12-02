# GaussianSplats — conformance

_Generated. Levels 1 · 1 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| GaussianSplats | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, V41-GAUSSIAN-SPLATS, V41-QUATERNION | X3DBoundedObject, X3DChildNode |

## Findings

- **V41-GAUSSIAN-SPLATS** [major/OPEN] — §ISO/IEC 19775-1 v4.1 CD GaussianSplats component: GaussianSplats (new in the 2026-11-08 UOM) parses and round-trips with its MFQuaternion orientations, but the render feed does not extract splats and glTF export skips them.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.

