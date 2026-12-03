"""Headless GL regression for X3D 4.1 GaussianSplats in the OpenGL PoC.

The camera is at z = 10 (fieldOfView pi/4 across the 720-pixel height), so a
unit at the origin spans about 87 pixels. Checks, as in the CPU renderer's
splat_render_test: an opaque red splat covers the centre and fades beyond
3 sigma; a splat stretched along x reaches along x but not y, and turning it
90 degrees about z swaps that; the nearer of two splats wins; an opaque Box in
front hides a splat.
"""
import pathlib
from gl_test_helpers import render as render_gl, pixels as screenshot_pixels
import sys
import tempfile

renderer = pathlib.Path(sys.argv[1])


def dc(r, g, b):
    return ' '.join(f'{(c - 0.5) / 0.2820948:.6f}' for c in (r, g, b))


RED, GREEN = dc(1, 0, 0), dc(0, 1, 0)


def splat(position, scale, color, orientation='0 0 0 1'):
    return (f'<GaussianSplats positions="{position}" scales="{scale}" '
            f'orientations="{orientation}" opacities="1" '
            f'sphericalHarmonicsDegree0Coef0="{color}"/>')


def render(tmp, name, body):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    scene.write_text(f'''<X3D profile="Full" version="4.1"><Scene>
<Background skyColor="0 0 0"/>
<Viewpoint position="0 0 10"/><NavigationInfo headlight="false"/>
{body}
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def pixel(dx, dy):
        x, y = width // 2 + dx, height // 2 - dy  # rows are top-down
        offset = (y * width + x) * 3
        return tuple(data[offset:offset + 3])
    return pixel


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    p = render(tmp, 'round', splat('0 0 0', '0.3 0.3 0.3', RED))
    assert p(0, 0)[0] > 240 and p(0, 0)[1] < 20, p(0, 0)
    assert sum(p(120, 0)) < 20, p(120, 0)  # 0.3 units ~ 26 px sigma

    p = render(tmp, 'long', splat('0 0 0', '1 0.1 0.1', RED))
    assert p(60, 0)[0] > 150 and sum(p(0, 60)) < 20, (p(60, 0), p(0, 60))
    p = render(tmp, 'turned', splat('0 0 0', '1 0.1 0.1', RED, '0 0 0.7071068 0.7071068'))
    assert p(0, 60)[0] > 150 and sum(p(60, 0)) < 20, (p(0, 60), p(60, 0))

    for name, body in {
        'near-last': splat('0 0 0', '0.3 0.3 0.3', RED) + splat('0 0 1', '0.3 0.3 0.3', GREEN),
        'near-first': splat('0 0 1', '0.3 0.3 0.3', GREEN) + splat('0 0 0', '0.3 0.3 0.3', RED),
    }.items():
        p = render(tmp, name, body)
        assert p(0, 0)[1] > 240 and p(0, 0)[0] < 20, (name, p(0, 0))

    p = render(tmp, 'hidden', splat('0 0 0', '0.3 0.3 0.3', RED) +
               '<Transform translation="0 0 2"><Shape><Appearance>'
               '<UnlitMaterial emissiveColor="0 0 1"/></Appearance>'
               '<Box size="1 1 1"/></Shape></Transform>')
    assert p(0, 0)[2] > 240 and p(0, 0)[0] < 20, p(0, 0)
    print('GL GaussianSplats: ellipse kernel, orientation, sorting and depth test')
