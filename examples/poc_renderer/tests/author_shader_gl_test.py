"""Headless GL regression for scene-authored shaders (§31, Annex I).

The SDK selects each Appearance's shader against the PoC's GL compiler and
hands the program over on RenderItem::shaderProgram. A selected program links
every part (geometry and tessellation included) and draws with its author
<field> uniforms (SF values, MF arrays, SFImage int arrays and 2D, cube and 3D
texture samplers); one that does not compile is skipped for the next shader,
or for the fixed-function material when none is left.
"""
import pathlib
from gl_test_helpers import render as render_gl, pixels as screenshot_pixels
import sys
import tempfile

renderer = pathlib.Path(sys.argv[1])

VERT = '''#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 modelViewMatrix;
uniform mat4 projectionMatrix;
void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(aPos, 1.0); }'''


def frag(body):
    return f'''#version 330 core
uniform vec3 uColor;
out vec4 FragColor;
void main() {{ {body} }}'''


def composed(body, color='1 0 0'):
    return f'''<ComposedShader language="GLSL">
<field name="uColor" type="SFColor" accessType="inputOutput" value="{color}"/>
<ShaderPart type="VERTEX"><![CDATA[{VERT}]]></ShaderPart>
<ShaderPart type="FRAGMENT"><![CDATA[{frag(body)}]]></ShaderPart>
</ComposedShader>'''


def center(tmp, name, shaders, extra=''):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    # The material alone draws blue (emissive, unlit by the absent headlight).
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Viewpoint position="0 0 6"/><NavigationInfo headlight="false"/>
<Shape><Appearance><Material emissiveColor="0 0 1" diffuseColor="0 0 0"/>
{shaders}</Appearance><Box size="2 2 2"/></Shape>
{extra}</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)
    offset = ((height // 2) * width + width // 2) * 3
    return tuple(data[offset:offset + 3])


def near(pixel, rgb):
    return all(abs(a - b) < 40 for a, b in zip(pixel, rgb))


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    material = center(tmp, 'material', '')
    assert near(material, (0, 0, 255)), material

    selected = center(tmp, 'selected', composed('FragColor = vec4(uColor, 1.0);'))
    assert near(selected, (255, 0, 0)), selected

    fallthrough = center(tmp, 'fallthrough',
                         composed('FragColor = vec4(uColor, 1.0) +;') +
                         composed('FragColor = vec4(uColor, 1.0);', '0 1 0'))
    assert near(fallthrough, (0, 255, 0)), fallthrough

    invalid = center(tmp, 'invalid', composed('FragColor = vec4(uColor, 1.0) +;'))
    assert near(invalid, (0, 0, 255)), invalid

    # Each stage compiles, but conflicting uniform types fail program linkage.
    mismatch = composed('FragColor = vec4(uColor, 1.0);').replace(
        'uniform mat4 modelViewMatrix;',
        'uniform float uColor; uniform mat4 modelViewMatrix;').replace(
        'vec4(aPos, 1.0)', 'vec4(aPos * uColor, 1.0)')
    link_failure = center(tmp, 'link-failure', mismatch)
    assert near(link_failure, (0, 0, 255)), link_failure

    # SFNode -> sampler2D, MFNode -> sampler2D[], MF -> arrays.
    arrays = center(tmp, 'arrays', f'''<ComposedShader language="GLSL">
<field name="uTex" type="SFNode" accessType="inputOutput">
<PixelTexture image="1 1 3 0x00FF00"/></field>
<field name="uLayers" type="MFNode" accessType="inputOutput">
<PixelTexture image="1 1 3 0xFF0000"/><PixelTexture image="1 1 3 0x0000FF"/></field>
<field name="uW" type="MFFloat" accessType="inputOutput" value="0 0 0.5"/>
<field name="uP" type="MFVec3f" accessType="inputOutput" value="0 0 0 0.25 0 0"/>
<ShaderPart type="VERTEX"><![CDATA[{VERT}]]></ShaderPart>
<ShaderPart type="FRAGMENT"><![CDATA[#version 330 core
uniform sampler2D uTex;
uniform sampler2D uLayers[2];
uniform float uW[3];
uniform vec3 uP[2];
out vec4 FragColor;
void main() {{
  FragColor = vec4(texture(uTex, vec2(0.5)).g * uW[2],
                   texture(uLayers[1], vec2(0.5)).b, uP[1].x, 1.0);
}}]]></ShaderPart>
</ComposedShader>''')
    assert near(arrays, (128, 255, 64)), arrays

    def stages(*parts, fields=''):
        body = ''.join(f'<ShaderPart type="{t}"><![CDATA[{src}]]></ShaderPart>\n'
                       for t, src in parts)
        return f'<ComposedShader language="GLSL">{fields}\n{body}</ComposedShader>'

    def colour_frag(varying):
        return f'''#version 330 core
in vec3 {varying};
out vec4 FragColor;
void main() {{ FragColor = vec4({varying}, 1.0); }}'''

    # A GEOMETRY part links between the vertex and fragment stages: the
    # fragment input exists only because the geometry stage writes it.
    geometry = center(tmp, 'geometry', stages(
        ('VERTEX', VERT),
        ('GEOMETRY', '''#version 330 core
layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;
out vec3 gColor;
void main() {
  for (int i = 0; i < 3; ++i) {
    gl_Position = gl_in[i].gl_Position;
    gColor = vec3(0.0, 1.0, 0.0);
    EmitVertex();
  }
  EndPrimitive();
}'''),
        ('FRAGMENT', colour_frag('gColor'))))
    assert near(geometry, (0, 255, 0)), geometry

    # TESS_CONTROL and TESS_EVALUATION parts tessellate the Box's triangles
    # (drawn as patches) and the evaluation stage feeds the fragment stage.
    tessellation = center(tmp, 'tessellation', stages(
        ('VERTEX', VERT),
        ('TESS_CONTROL', '''#version 400 core
layout(vertices = 3) out;
void main() {
  gl_out[gl_InvocationID].gl_Position = gl_in[gl_InvocationID].gl_Position;
  if (gl_InvocationID == 0) {
    gl_TessLevelOuter[0] = 2.0; gl_TessLevelOuter[1] = 2.0;
    gl_TessLevelOuter[2] = 2.0; gl_TessLevelInner[0] = 2.0;
  }
}'''),
        ('TESS_EVALUATION', '''#version 400 core
layout(triangles, equal_spacing, ccw) in;
out vec3 tColor;
void main() {
  gl_Position = gl_TessCoord.x * gl_in[0].gl_Position +
                gl_TessCoord.y * gl_in[1].gl_Position +
                gl_TessCoord.z * gl_in[2].gl_Position;
  tColor = vec3(1.0, 1.0, 0.0);
}'''),
        ('FRAGMENT', colour_frag('tColor'))))
    assert near(tessellation, (255, 255, 0)), tessellation

    # Annex I Table I.2: an environment texture binds to samplerCube with the
    # Figure 34.1 faces (front -Z, back +Z, each upright from the centre), and
    # a 3D texture to sampler3D. White would mean an unbound sampler.
    cube = center(tmp, 'sampler-cube', stages(
        ('VERTEX', VERT),
        ('FRAGMENT', '''#version 330 core
uniform samplerCube uCube;
out vec4 FragColor;
void main() {
  FragColor = vec4(texture(uCube, vec3(-0.5, 0.0, -1.0)).r,
                   texture(uCube, vec3(0.5, 0.0, -1.0)).r,
                   texture(uCube, vec3(0.0, 0.5, 1.0)).b, 1.0);
}'''),
        fields='''<field name="uCube" type="SFNode" accessType="inputOutput">
<ComposedCubeMapTexture>
<PixelTexture containerField="frontTexture" image="2 1 3 0xFF0000 0x00FF00"/>
<PixelTexture containerField="backTexture" image="1 2 3 0xFF0000 0x0000FF"/>
<PixelTexture containerField="leftTexture" image="1 1 3 0x000000"/>
<PixelTexture containerField="rightTexture" image="1 1 3 0x000000"/>
<PixelTexture containerField="topTexture" image="1 1 3 0x000000"/>
<PixelTexture containerField="bottomTexture" image="1 1 3 0x000000"/>
</ComposedCubeMapTexture></field>'''))
    assert near(cube, (255, 0, 255)), cube

    # A GeneratedCubeMapTexture used only by a shader field is still rendered
    # (from the Shape, without it): the red Box behind lies along -Z.
    generated = center(tmp, 'sampler-generated-cube', stages(
        ('VERTEX', VERT),
        ('FRAGMENT', '''#version 330 core
uniform samplerCube uCube;
out vec4 FragColor;
void main() {
  FragColor = vec4(texture(uCube, vec3(0.0, 0.0, -1.0)).r,
                   texture(uCube, vec3(0.0, 0.0, 1.0)).r, 0.0, 1.0);
}'''),
        fields='''<field name="uCube" type="SFNode" accessType="inputOutput">
<GeneratedCubeMapTexture update="ALWAYS" size="16"/></field>'''),
        extra='''<Transform translation="0 0 -20"><Shape><Appearance>
<Material emissiveColor="1 0 0" diffuseColor="0 0 0"/></Appearance>
<Box size="30 30 1"/></Shape></Transform>''')
    assert near(generated, (255, 0, 0)), generated

    volume = center(tmp, 'sampler-3d', stages(
        ('VERTEX', VERT),
        ('FRAGMENT', '''#version 330 core
uniform sampler3D uVolume;
out vec4 FragColor;
void main() {
  FragColor = vec4(texture(uVolume, vec3(0.25, 0.5, 0.25)).r,
                   texture(uVolume, vec3(0.25, 0.5, 0.25)).g,
                   texture(uVolume, vec3(0.25, 0.5, 0.75)).b, 1.0);
}'''),
        fields='''<field name="uVolume" type="SFNode" accessType="inputOutput">
<PixelTexture3D image="3 2 1 2 0xFF0000 0x00FF00 0x0000FF 0xFFFFFF"/></field>'''))
    assert near(volume, (255, 0, 255)), volume

    # Table I.3: SFImage -> int[] (width, height, components, pixels).
    image = center(tmp, 'sfimage', stages(
        ('VERTEX', VERT),
        ('FRAGMENT', '''#version 330 core
uniform int uImage[5];
out vec4 FragColor;
void main() {
  FragColor = vec4(float(uImage[0]) / 4.0, float(uImage[4] == 0x00FF00),
                   float(uImage[2]) / 3.0, 1.0);
}'''),
        fields='<field name="uImage" type="SFImage" accessType="inputOutput" '
               'value="2 1 3 0xFF0000 0x00FF00"/>'))
    assert near(image, (128, 255, 255)), image
    print('GL author shaders: selection, uniforms, texture and array fields, '
          'geometry and tessellation stages, samplerCube (generated cubes too), '
          'sampler3D, SFImage and fallback OK')
