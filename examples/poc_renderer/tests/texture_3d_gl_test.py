"""Headless GL regression for §33 3D textures.

An unlit 4 x 4 quad at z = 0 faces a camera on +Z. Its 3D texture is
2 x 1 x 2: slice 0 red | green, slice 1 blue | yellow. Pixels over x = -1 and
x = +1 (s = 0.25 and 0.75, the texel centres) name the texel sampled. The same
scenes and expectations are pinned for the CPU reference host by
examples/cpu_raster/tests/texture_3d_test.cpp:
  * PixelTexture3D with the §33.2.4 default coordinates: r = 0 (slice 0).
  * TextureCoordinate3D r = 1 selects slice 1.
  * TextureTransform3D translation s + 0.5 with repeatS swaps the halves.
  * ComposedTexture3D stacks two PixelTexture slices.
  * ImageTexture3D decodes an NRRD file to the same volume.
  * On a quad leaning from z = +1 to -1, the default R at y = 0 is 0.5 and
    blends both slices; as a later MultiTexture stage the 3D texture takes the
    2D default coordinates instead, r = 0 (§33.2.4).
"""
import math
import pathlib
import sys
import tempfile
from gl_test_helpers import render as render_gl, pixels as screenshot_pixels

renderer = pathlib.Path(sys.argv[1])
DISTANCE = 10.0
TAN = math.tan(math.pi / 8)  # default fieldOfView
PIXEL3D = ('<PixelTexture3D repeatS="true" '
           'image="3 2 1 2 0xFF0000 0x00FF00 0x0000FF 0xFFFF00"/>')
TEXELS = {'r': (1, 0, 0), 'g': (0, 1, 0), 'b': (0, 0, 1), 'y': (1, 1, 0)}


QUAD = '-2 -2 0, 2 -2 0, 2 2 0, -2 2 0'
LEANING = '-2 -2 1, 2 -2 1, 2 2 -1, -2 2 -1'  # R = 0.5 at y = 0 by default


def render(tmp, name, appearance, tex_coord='', points=QUAD):
    scene = tmp / f'{name}.x3d'
    output = tmp / f'{name}.ppm'
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/><Viewpoint position="0 0 {DISTANCE}"/>
<NavigationInfo headlight="false"/>
<Shape><Appearance>{appearance}</Appearance>
<IndexedFaceSet coordIndex="0 1 2 3 -1">
<Coordinate point="{points}"/>{tex_coord}</IndexedFaceSet></Shape>
</Scene></X3D>''')
    render_gl(renderer, scene, output)
    width, height, data = screenshot_pixels(output)

    def texel(x):
        """The texel colour at quad point (x, 0) ('?' when none is close)."""
        column = width // 2 + round(x / DISTANCE / TAN * (height / 2))
        offset = ((height // 2) * width + column) * 3
        rgb = tuple(c / 255 for c in data[offset:offset + 3])
        best = min(TEXELS, key=lambda k: sum((a - b) ** 2 for a, b in zip(rgb, TEXELS[k])))
        ok = sum((a - b) ** 2 for a, b in zip(rgb, TEXELS[best])) < 0.05
        return best if ok else f'?{rgb}'
    texel.raw = lambda x: tuple(data[((height // 2) * width + width // 2 +
                                      round(x / DISTANCE / TAN * (height / 2))) * 3 + k] / 255
                                for k in range(3))
    return texel


with tempfile.TemporaryDirectory() as directory:
    tmp = pathlib.Path(directory)
    nrrd = tmp / 'volume.nrrd'
    nrrd.write_text('NRRD0004\ntype: uchar\ndimension: 4\nsizes: 3 2 1 2\n'
                    'kinds: RGB-color domain domain domain\nencoding: ascii\n\n'
                    '255 0 0  0 255 0  0 0 255  255 255 0\n')
    cases = [
        ('default', PIXEL3D, '', 'rg'),
        ('coord3d', PIXEL3D,
         '<TextureCoordinate3D point="0 0 1, 1 0 1, 1 1 1, 0 1 1"/>', 'by'),
        ('transform', PIXEL3D + '<TextureTransform3D translation="0.5 0 0"/>', '', 'gr'),
        ('composed', '<ComposedTexture3D>'
                     '<PixelTexture image="2 1 3 0x0000FF 0xFFFF00"/>'
                     '<PixelTexture image="2 1 3 0xFF0000 0x00FF00"/>'
                     '</ComposedTexture3D>', '', 'by'),
        ('image', f'<ImageTexture3D url=\'"{nrrd.name}"\'/>', '', 'rg'),
    ]
    for name, appearance, tex_coord, want in cases:
        texel = render(tmp, name, appearance, tex_coord)
        got = texel(-1.0) + texel(1.0)
        assert got == want, (name, want, got)
    blend = render(tmp, 'leaning', PIXEL3D, '', LEANING).raw(-1.0)
    assert blend[0] > 0.3 and blend[2] > 0.3 and abs(blend[0] - blend[2]) < 0.05 \
        and blend[1] < 0.05, blend
    multi = render(tmp, 'multi', '<MultiTexture mode=\'"MODULATE" "MODULATE"\'>'
                   '<PixelTexture image="1 1 1 0xFF"/>' + PIXEL3D + '</MultiTexture>',
                   '', LEANING)
    assert multi(-1.0) + multi(1.0) == 'rg', ('multi', multi(-1.0), multi(1.0))
    print(f'GL 3D textures: PixelTexture3D, TextureCoordinate3D, TextureTransform3D, '
          f'ComposedTexture3D and NRRD ImageTexture3D sample ({len(cases)} scenes)')
