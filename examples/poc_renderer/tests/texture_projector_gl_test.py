"""Headless GL regression for §42 texture projectors in the OpenGL PoC
(ADR-0061).

A white plane at z = 0 faces a camera on +Z with the headlight off and no
other light. A projector 5 in front of it casts a 2 x 2 PixelTexture (red,
green bottom; blue, yellow top), so each quadrant of the projected square
takes that texel's colour and the plane stays unlit outside the volume.
  * TextureProjector (perspective, fieldOfView 0.6) and
    TextureProjectorParallel (fieldOfView -1 -1 1 1), in Phong and PBR.
  * A scoped projector (global FALSE) in another group does not light it.
  * nearDistance beyond the plane leaves it unlit.
  * shadows TRUE: a box between the projector and the plane casts a shadow
    (§42.3.1 shadows and shadowIntensity, as for a light): the plane beside
    the box, where the camera still sees it, loses the projected light by
    shadowIntensity. The same cases are pinned for the CPU reference host by
    examples/cpu_raster/tests/texture_projector_test.cpp.
Colours are compared after subtracting the unlit corner, which PBR's constant
ambient floor keeps above black. Before this change the plane stayed unlit.
"""
import math
import pathlib
from gl_test_helpers import render as render_gl, pixels as screenshot_pixels
import sys
import tempfile

renderer = pathlib.Path(sys.argv[1])
HALF = 10 * math.tan(math.pi / 8)  # half the view height on the plane
TEXTURE = ('<PixelTexture containerField="texture" '
           'image="2 2 3 0xFF0000 0x00FF00 0x0000FF 0xFFFF00"/>')
PERSPECTIVE = ('<TextureProjector location="0 0 5" direction="0 0 -1" upVector="0 1 0" '
               'fieldOfView="0.6" {extra}>' + TEXTURE + '</TextureProjector>')
PARALLEL = ('<TextureProjectorParallel location="0 0 5" direction="0 0 -1">' + TEXTURE +
            '</TextureProjectorParallel>')
MATERIALS = {
    'phong': '<Material diffuseColor="1 1 1"/>',
    'pbr': '<PhysicalMaterial baseColor="1 1 1" metallic="0" roughness="1"/>',
}
HUES = {'R': (1, 0, 0), 'G': (0, 1, 0), 'B': (0, 0, 1), 'Y': (1, 1, 0)}


def render(tmp, name, projector, material, extra=''):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/><NavigationInfo headlight="false"/>
<Viewpoint position="0 0 10"/>
{projector}{extra}
<Shape><Appearance>{material}</Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">
<Coordinate point="-10 -10 0 10 -10 0 10 10 0 -10 10 0"/></IndexedFaceSet></Shape>
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def pixel(column, row):
        offset = (row * width + column) * 3
        return [c / 255 for c in data[offset:offset + 3]]
    base = pixel(2, 2)

    def hue(x, y):
        """The hue the plane point (x, y) adds over the unlit corner."""
        column = width // 2 + round(x / HALF * (height / 2))
        row = height // 2 - round(y / HALF * (height / 2))
        c = [a - b for a, b in zip(pixel(column, row), base)]
        peak = max(c)
        if peak < 0.05:
            return '.'
        n = [v / peak for v in c]
        for name, rgb in HUES.items():
            if sum((a - b) ** 2 for a, b in zip(n, rgb)) < 0.05:
                return name
        return f'?{c}'
    # The plane point's RGB (0..1) as drawn.
    hue.rgb = lambda x, y: pixel(width // 2 + round(x / HALF * (height / 2)),
                                 height // 2 - round(y / HALF * (height / 2)))
    return hue


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    half = 5 * math.tan(0.3)  # perspective half-extent on the plane
    for material_name, material in MATERIALS.items():
        hue = render(tmp, f'{material_name}-perspective', PERSPECTIVE.format(extra=''), material)
        q, out = half / 2, half * 1.5
        got = [hue(-q, -q), hue(q, -q), hue(-q, q), hue(q, q), hue(out, 0), hue(0, out)]
        assert got == ['R', 'G', 'B', 'Y', '.', '.'], (material_name, 'perspective', got)

        hue = render(tmp, f'{material_name}-parallel', PARALLEL, material)
        got = [hue(-0.5, -0.5), hue(0.5, 0.5), hue(-1.5, 0)]
        assert got == ['R', 'Y', '.'], (material_name, 'parallel', got)

    material = MATERIALS['phong']
    hue = render(tmp, 'scoped', '<Group>' + PERSPECTIVE.format(extra='global="false"') +
                 '</Group>', material)
    assert hue(0.1, 0.1) == '.', ('scope', hue(0.1, 0.1))
    hue = render(tmp, 'near', PERSPECTIVE.format(extra='nearDistance="6"'), material)
    assert hue(half / 2, half / 2) == '.', ('nearDistance', hue(half / 2, half / 2))

    # Shadows, with a red 1 x 1 texture: a 0.7-wide box at z = 2.5 shadows the
    # plane out to 0.7 from the axis (twice its size, seen from z = 5); the
    # camera's view of the plane is hidden only out to 0.47, so (-0.6, -0.6)
    # shows the shadow and (1, 1) stays lit.
    red = '<PixelTexture containerField="texture" image="1 1 3 0xFF0000"/>'

    def projector(attributes):
        return (f'<TextureProjector location="0 0 5" direction="0 0 -1" fieldOfView="0.6" '
                f'{attributes}>{red}</TextureProjector>')
    box = ('<Transform translation="0 0 2.5"><Shape><Appearance><Material/></Appearance>'
           '<Box size="0.7 0.7 0.1"/></Shape></Transform>')
    for material_name, material in MATERIALS.items():
        plain = render(tmp, f'{material_name}-unshadowed', projector(''), material, box)
        assert plain(-0.6, -0.6) == 'R', (material_name, 'unshadowed', plain(-0.6, -0.6))
        full = render(tmp, f'{material_name}-shadow', projector('shadows="true"'), material, box)
        assert full(-0.6, -0.6) == '.', (material_name, 'shadow', full(-0.6, -0.6))
        assert full(1, 1) == 'R', (material_name, 'beside shadow', full(1, 1))
        half_hue = render(tmp, f'{material_name}-half', projector(
            'shadows="true" shadowIntensity="0.5"'), material, box)
        assert half_hue(-0.6, -0.6) == 'R', (material_name, 'half', half_hue(-0.6, -0.6))
        reds = [h.rgb(-0.6, -0.6)[0] for h in (plain, half_hue, full)]
        assert reds[2] + 0.1 < reds[1] < reds[0] - 0.1, (material_name, reds)
    # Parallel: the shadow is the box's own size. A 0.3-wide box at
    # (-0.6, -0.6, 2.5) is seen over (-0.8, -0.8) on the plane, so the plane at
    # (-0.6, -0.6) shows its shadow.
    parallel = (f'<TextureProjectorParallel location="0 0 5" direction="0 0 -1" '
                f'shadows="true">{red}</TextureProjectorParallel>')
    offset = ('<Transform translation="-0.6 -0.6 2.5"><Shape><Appearance><Material/>'
              '</Appearance><Box size="0.3 0.3 0.1"/></Shape></Transform>')
    material = MATERIALS['phong']
    lit = render(tmp, 'parallel-lit', parallel, material)
    assert lit(-0.6, -0.6) == 'R', ('parallel lit', lit(-0.6, -0.6))
    shadowed = render(tmp, 'parallel-shadow', parallel, material, offset)
    assert shadowed(-0.6, -0.6) == '.', ('parallel shadow', shadowed(-0.6, -0.6))
    print('GL texture projectors: perspective and parallel quadrants in Phong and PBR, '
          'scope, near range and shadows OK')
