# Shaders — conformance

_Generated. Levels 1 · 8 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| ComposedShader | 1 | ✓ | — | — | DELTA-DIRECTOUTPUT-AUTHOR, DELTA-SHADER-AUTHOR-NODE, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-SHADER, REQ-SHADER-2, REQ-SHADER-3, ROUTE-IO-ALIAS, SHADER-AUTHOR-FIELD-CODECS, SHADER-AUTHOR-FIELD-CODECS-READ | X3DAppearanceChildNode, X3DProgrammableShaderObject, X3DShaderNode |
| FloatVertexAttribute | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SHDR-1 | X3DGeometricPropertyNode, X3DVertexAttributeNode |
| Matrix3VertexAttribute | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SHDR-1 | X3DGeometricPropertyNode, X3DVertexAttributeNode |
| Matrix4VertexAttribute | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, SHDR-1 | X3DGeometricPropertyNode, X3DVertexAttributeNode |
| PackagedShader | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, REQ-SHADER, ROUTE-IO-ALIAS, SHADER-AUTHOR-FIELD-CODECS, SHADER-AUTHOR-FIELD-CODECS-READ | X3DAppearanceChildNode, X3DProgrammableShaderObject, X3DShaderNode, X3DUrlObject |
| ProgramShader | 1 | ✓ | — | — | DELTA-DIRECTOUTPUT-AUTHOR, DELTA-SHADER-AUTHOR-NODE, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-SHADER, REQ-SHADER-2, REQ-SHADER-3, ROUTE-IO-ALIAS | X3DAppearanceChildNode, X3DShaderNode |
| ShaderPart | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, REQ-SHADER, ROUTE-IO-ALIAS | X3DUrlObject |
| ShaderProgram | 1 | ✓ | — | — | DELTA-DIRECTOUTPUT-AUTHOR, DELTA-SHADER-AUTHOR-NODE, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, REQ-SHADER, REQ-SHADER-2, REQ-SHADER-3, ROUTE-IO-ALIAS, SHADER-AUTHOR-FIELD-CODECS, SHADER-AUTHOR-FIELD-CODECS-READ | X3DProgrammableShaderObject, X3DUrlObject |

## Findings

- **DELTA-SHADER-AUTHOR-NODE** [major/FIXED] — §ISO/IEC 19775-1 §31.2.4: Replacing an SFNode or MFNode shader author field rebuilds extraction dependencies on its new subtree.
  - Structural classification consults the effective static and author field table. Tests: shader_selection_test.cpp replacement author texture remains a live shader dependency, for both field types.
- **DELTA-DIRECTOUTPUT-AUTHOR** [major/FIXED] — §ISO/IEC 19775-1 §29.2.6, §31.2.4: Script directOutput writes to shader author fields notify dirty tracking and update extracted uniforms.
  - SaiContext uses the dirty-aware execution-context write for static and author fields, retaining direct value mutation semantics. Type-mismatched author writes leave values and dirtiness unchanged. Tests: shader_selection_test.cpp directOutput author uniform writes reach the render delta.
- **REQ-SHADER** [major/FIXED] — §31.2.2.3; 31.2.4; 31.3.2; 31.4: Scene-authored programs never populated RenderItem.shaderProgram or drove shader selection outputs.
  - shader_selection_test.cpp, author_shader_gl_test.py: GLSL shader selection and host validation produce the selected stage sources.
- **SHADER-AUTHOR-FIELD-CODECS-READ** [major/FIXED] — §ISO/IEC 19776-2 A.3; ISO/IEC 19776-5 Annex A: Classic and JSON readers capture programmable-shader author field declarations and defaults.
  - Reader-side closure of SHADER-AUTHOR-FIELD-CODECS; writer behavior is tracked separately. Test: reader_audit_test.cpp, Classic and JSON capture programmable shader author fields.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **SHADER-AUTHOR-FIELD-CODECS** [major/FIXED] — §ISO/IEC 19775-1, 31; ISO/IEC 19776-2, A.3: XML, canonical XML, and JSON writers retain programmable shader author declarations.
  - Writer half; Classic already emits declarations. JSON and Classic reader checks remain WARN pending the separate reader fixes.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **SHDR-1** [minor/CLOSED] — §31.4.2: Custom vertex-attribute nodes silently dropped — 'attrib' children never read.
  - Fixed: MeshBuilder extracts FloatVertexAttribute (1-4 components), Matrix3VertexAttribute (9), and Matrix4VertexAttribute (16) into named MeshData vertex streams, expanded by coordIndex alongside positions. Covered by custom vertex attributes follow expanded coordinate vertices in mesh_builder_attributes_test.cpp.
- **REQ-SHADER-2** [minor/FIXED] — §31.2.4; 31.4: Texture (SFNode/MFNode) and array (MF) author-field uniforms reach the program descriptor and both reference hosts bind them.
  - shader_selection_test.cpp, author_shader_test.cpp: MF author fields and texture-valued node fields become shader bindings.
- **REQ-SHADER-3** [minor/FIXED] — §31.2.2; 31.2.4; Annex I: Geometry and tessellation stages link in the GL host, cube and 3D textures reach samplerCube and sampler3D uniforms, SFImage fields reach int arrays, and node-valued author fields round-trip in every encoding.
  - FIXED (2026-12-06): the GL PoC links every part (linkAuthorProgram: VERTEX, FRAGMENT, GEOMETRY, TESS_CONTROL, TESS_EVALUATION; tessellation needs GL 4.0 or ARB_tessellation_shader, else the program is invalid) and draws GL_PATCHES for a program with a TESS_EVALUATION part. The CPU host runs no GEOMETRY or tessellation stage, so its validator reports such a program invalid and selection moves on (§31.2.2.3). Annex I Table I.2 samplers: both hosts bind X3DTexture3DNode fields to sampler3D and X3DEnvironmentTextureNode fields (Composed, Image and GeneratedCubeMapTexture) to samplerCube; the PoC converts its six-layer cube to a GL_TEXTURE_CUBE_MAP on the GPU, and a generated cube used only by a shader field is rendered in both hosts. Table I.3: SFImage and MFImage fields fill ShaderFieldBinding::elements as int[] (width, height, components, packed pixels); SFString and MFString have no GLSL form. Classic VRML and JSON readers and all writers carry ComposedShader, ShaderProgram and PackagedShader author fields, node-valued ones included. Tests: shader_selection_test (SFImage/MFImage ints, cube and 3D kinds, extra stages, Classic and JSON node fields), author_shader_test (cpu_raster), author_shader_gl_test.py.

