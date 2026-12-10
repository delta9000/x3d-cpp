"""Headless GL regression for LocalFog in the OpenGL PoC (§24.4.3).

A LocalFog fogs only the geometry of its enclosing grouping node, in place of
the bound global Fog. Two boxes stand side by side, both well past a short
visibilityRange: the left one shares a Group with a green LocalFog, the right
one sees only the blue global Fog. Each built-in program (Phong, PBR, unlit)
must draw the left box green and the right one blue, and a disabled LocalFog
must leave the global Fog in charge of both.

§24.4.3 FogCoordinate: a red quad 5 m away under a blue Fog with a 100 m range
is barely fogged by distance; with authored depths of 0.5 it is half blue in
each program, and depths 0 and 1 at its two sides fog the left edge less than
the right.
"""
import pathlib
from gl_test_helpers import render as render_gl, pixels as screenshot_pixels
import sys
import tempfile

renderer = pathlib.Path(sys.argv[1])
DISTANCE = 6.0
FRONT = 1.0  # half the box size: the front faces sit at z = 1.


def render(tmp, name, material, local_enabled, scaled=False):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    box = f'<Shape><Appearance>{material}</Appearance><Box size="2 2 2"/></Shape>'
    global_fog = '<Fog color="0 0 1" visibilityRange="2"/>'
    local_fog = f'<LocalFog color="0 1 0" visibilityRange="2" enabled="{local_enabled}"/>'
    if scaled:
        global_fog = f'<Transform translation="6 5 4" scale="4 4 1">{global_fog}</Transform>'
        local_fog = (f'<Transform scale="4 4 1">{local_fog}'
                     f'<Transform scale="0.25 0.25 1">{box}</Transform></Transform>')
    else:
        local_fog += box
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/>
<Viewpoint position="0 0 {DISTANCE}"/><NavigationInfo headlight="false"/>
{global_fog}
<Transform translation="-1.5 0 0">{local_fog}</Transform>
<Transform translation="1.5 0 0">{box}</Transform>
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def pixel(eye_x):
        scale = (height / 2) / ((DISTANCE - FRONT) * 0.41421356)
        offset = ((height // 2) * width + width // 2 + round(eye_x * scale)) * 3
        return tuple(data[offset:offset + 3])
    return pixel


def near(pixel, rgb):
    return all(abs(a - b) < 40 for a, b in zip(pixel, rgb))


MATERIALS = {
    'phong': '<Material emissiveColor="1 0 0" diffuseColor="0 0 0"/>',
    'pbr': '<PhysicalMaterial emissiveColor="1 0 0" baseColor="0 0 0"/>',
    'unlit': '<UnlitMaterial emissiveColor="1 0 0"/>',
}

def render_depths(tmp, name, material, depths):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    fog = f'<FogCoordinate depth="{depths}"/>' if depths else ''
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/>
<Viewpoint position="0 0 5"/><NavigationInfo headlight="false"/>
<Fog color="0 0 1" visibilityRange="100"/>
<Shape><Appearance>{material}</Appearance>
<IndexedFaceSet solid="false" coordIndex="0 1 2 3 -1">
<Coordinate point="-1 -1 0 1 -1 0 1 1 0 -1 1 0"/>{fog}
</IndexedFaceSet></Shape>
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def pixel(fraction):  # fraction of the window width, on the middle row.
        offset = ((height // 2) * width + round(width * fraction)) * 3
        return tuple(data[offset:offset + 3])
    return pixel


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    for name, material in MATERIALS.items():
        scoped = render(tmp, f'{name}-local', material, 'true')
        assert near(scoped(-1.5), (0, 255, 0)), (name, scoped(-1.5))
        assert near(scoped(1.5), (0, 0, 255)), (name, scoped(1.5))
        scaled = render(tmp, f'{name}-scaled', material, 'true', scaled=True)
        assert near(scaled(-1.5), (0, 255, 0)), (name, 'local fog frame', scaled(-1.5))
        assert near(scaled(1.5), (0, 0, 255)), (name, 'global fog frame', scaled(1.5))
        disabled = render(tmp, f'{name}-disabled', material, 'false')
        assert near(disabled(-1.5), (0, 0, 255)), (name, disabled(-1.5))
        assert near(disabled(1.5), (0, 0, 255)), (name, disabled(1.5))
        distance = render_depths(tmp, f'{name}-distance', material, '')
        assert near(distance(0.5), (255, 0, 0)), (name, 'distance fog', distance(0.5))
        half = render_depths(tmp, f'{name}-half', material, '0.5')
        assert near(half(0.5), (128, 0, 128)), (name, 'FogCoordinate 0.5', half(0.5))
        ramp = render_depths(tmp, f'{name}-ramp', material, '0 1 1 0')
        left, right = ramp(0.4), ramp(0.6)
        assert left[2] < right[2] and left[0] > right[0], (name, 'ramp', left, right)
    print('GL LocalFog: Phong, PBR and unlit fog in scope; global Fog elsewhere; '
          'FogCoordinate depths replace the distance')
