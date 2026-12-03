"""Headless GL regression for X3D §41 volume rendering in the OpenGL PoC.

The camera is at z = 10 (fieldOfView pi/4 across the 720-pixel height), so a
unit at the origin spans about 87 pixels. Checks, as in the CPU renderer's
volume_render_test: an opaque volume covers its box only; an opaque Box in
front hides it; a Box inside a thin volume stops the rays; a MAX projection
shows the brightest voxel; an iso-surface draws opaque; a segment can be
switched off; a lit ShadedVolumeStyle follows N.L; an EdgeEnhancement style
paints the edge colour where the normal is across the view.
"""
import pathlib
import sys
import tempfile

from gl_test_helpers import render as render_gl, pixels as screenshot_pixels

renderer = pathlib.Path(sys.argv[1])


def render(tmp, name, body, headlight='false'):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/>
<Viewpoint position="0 0 10"/><NavigationInfo headlight="{headlight}"/>
{body}
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def pixel(dx, dy):
        x, y = width // 2 + dx, height // 2 - dy  # rows are top-down
        offset = (y * width + x) * 3
        return tuple(data[offset:offset + 3])
    return pixel


def volume(values, style, size='4 4 4', dims='2 2 2', tag='VolumeData', extra=''):
    image = f'1 {size} ' + ' '.join(str(v) for v in values)
    return (f'<{tag} dimensions="{dims}" {extra}><PixelTexture3D containerField="voxels" '
            f'image="{image}"/>{style}</{tag}>')


MAGENTA = ('<OpacityMapVolumeStyle><PixelTexture containerField="transferFunction" '
           'image="2 1 4 0x00000000 0xFF00FFFF"/></OpacityMapVolumeStyle>')
BLUE_BOX = ('<Shape><Appearance><UnlitMaterial emissiveColor="0 0 1"/></Appearance>'
            '<Box size="0.5 0.5 0.5"/></Shape>')

with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    p = render(tmp, 'opaque', volume([255] * 64, MAGENTA))
    assert p(0, 0)[0] > 240 and p(0, 0)[2] > 240 and p(0, 0)[1] < 20, p(0, 0)
    assert p(70, -70)[0] > 240, p(70, -70)
    assert sum(p(140, 0)) < 20, p(140, 0)  # outside the box

    p = render(tmp, 'hidden', volume([255] * 64, MAGENTA) +
               f'<Transform translation="0 0 3">{BLUE_BOX}</Transform>')
    assert p(0, 0)[2] > 240 and p(0, 0)[0] < 20, p(0, 0)
    assert p(70, 0)[0] > 240, p(70, 0)

    p = render(tmp, 'inside', volume([8] * 64, '') + BLUE_BOX)
    assert p(0, 0)[2] > 215, p(0, 0)  # the Box through a thin layer
    assert p(70, 0)[2] < 80, p(70, 0)  # beside it the volume's full depth

    values = [230 if z == 1 else 40 for z in range(4) for _ in range(16)]
    p = render(tmp, 'mip', volume(values, '<ProjectionVolumeStyle/>'))
    assert abs(p(0, 0)[0] - 230) < 8, p(0, 0)

    # Values rise toward +z: the 0.5 surface is opaque mid-grey.
    iso = [z * 85 for z in range(4) for _ in range(16)]
    p = render(tmp, 'iso', volume(iso, '', tag='IsoSurfaceVolumeData', extra='surfaceValues="0.5"'))
    assert abs(p(0, 0)[0] - 128) < 16 and p(0, 0)[0] == p(0, 0)[2], p(0, 0)

    # Segments: left half id 0, right half id 1 (switched off).
    ids = [0 if x < 2 else 1 for _ in range(16) for x in range(4)]
    seg = (volume([255] * 64, '<PixelTexture3D containerField="segmentIdentifiers" image="1 4 4 4 '
                  + ' '.join(map(str, ids)) + '"/>' + MAGENTA,
                  tag='SegmentedVolumeData', extra='segmentEnabled="true false"'))
    p = render(tmp, 'segments', seg)
    assert p(-40, 0)[0] > 240, p(-40, 0)
    assert sum(p(40, 0)) < 20, p(40, 0)

    # Shaded with the headlight: normals facing the viewer are lit red,
    # normals across the view are dark.
    def shaded(normal):
        n = ' '.join([normal] * 64)
        return volume([255] * 64, '<ShadedVolumeStyle lighting="true">'
                      '<Material diffuseColor="1 0 0" ambientIntensity="0"/>'
                      f'<PixelTexture3D containerField="surfaceNormals" image="3 4 4 4 {n}"/>'
                      '</ShadedVolumeStyle>')
    p = render(tmp, 'lit', shaded('0x8080FF'), headlight='true')
    assert p(0, 0)[0] > 235 and p(0, 0)[1] < 20, p(0, 0)
    p = render(tmp, 'grazing', shaded('0xFF8080'), headlight='true')
    assert p(0, 0)[0] < 30, p(0, 0)

    edge = ' '.join(['0xFF8080'] * 64)
    p = render(tmp, 'edge', volume([255] * 64, '<EdgeEnhancementVolumeStyle edgeColor="0 1 0 1">'
               f'<PixelTexture3D containerField="surfaceNormals" image="3 4 4 4 {edge}"/>'
               '</EdgeEnhancementVolumeStyle>'))
    assert p(0, 0)[1] > 240 and p(0, 0)[0] < 20, p(0, 0)
    print('GL volumes: compositing, depth, projection, iso-surfaces, segments, shading, edges')
