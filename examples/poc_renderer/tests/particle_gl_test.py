"""Headless GL regression for X3D §40 particle systems in the OpenGL PoC.

The camera is at z = 10 (fieldOfView pi/4 across the 720-pixel height), so a
unit at the origin spans about 87 pixels. An ExplosionEmitter with speed 0
places every particle at the origin on the first tick, each 1 x 1. Checks, as
in the CPU renderer's particle_render_test: QUAD particles cover the centre in
the material colour and stop at the quad's edge; seen edge-on from +X, QUAD
particles vanish while SPRITE particles still face the camera; without a
Material the colour ramp colours the particles.
"""
import pathlib
import sys
import tempfile

from gl_test_helpers import render as render_gl, pixels as screenshot_pixels

renderer = pathlib.Path(sys.argv[1])
FRONT = 'position="0 0 10"'
SIDE = 'position="10 0 0" orientation="0 1 0 1.5707963"'
RED = '<Appearance><UnlitMaterial emissiveColor="1 0 0"/></Appearance>'
GREEN_RAMP = '<Color containerField="color" color="0 1 0 0 1 0"/>'


def render(tmp, name, body, viewpoint=FRONT):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/>
<Viewpoint {viewpoint}/><NavigationInfo headlight="false"/>
{body}
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def pixel(dx, dy):
        x, y = width // 2 + dx, height // 2 - dy  # rows are top-down
        offset = (y * width + x) * 3
        return tuple(data[offset:offset + 3])
    return pixel


def particles(kind, inner, extra=''):
    return (f'<ParticleSystem geometryType="{kind}" maxParticles="20" particleLifetime="100" '
            f'particleSize="1 1" {extra}><ExplosionEmitter containerField="emitter" speed="0"/>'
            f'{inner}</ParticleSystem>')


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    p = render(tmp, 'quad', particles('QUAD', RED))
    assert p(0, 0)[0] > 240 and p(0, 0)[1] < 20, p(0, 0)
    assert p(30, 30)[0] > 240, p(30, 30)
    assert sum(p(70, 0)) < 20, p(70, 0)  # beyond the half-unit quad

    p = render(tmp, 'quad_side', particles('QUAD', RED), SIDE)
    assert sum(p(20, 20)) < 20, p(20, 20)
    p = render(tmp, 'sprite_side', particles('SPRITE', RED), SIDE)
    assert p(20, 20)[0] > 240, p(20, 20)

    p = render(tmp, 'ramp', particles('QUAD', GREEN_RAMP, 'colorKey="0 10"'))
    assert p(0, 0)[1] > 240 and p(0, 0)[0] < 20, p(0, 0)

print('particle_gl_test: OK')
