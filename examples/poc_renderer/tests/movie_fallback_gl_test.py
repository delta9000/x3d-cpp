"""Render the tenth MovieTexture candidate from an Inline document's directory."""
from pathlib import Path
import shutil
import sys
import tempfile

from gl_test_helpers import pixels, render


renderer = Path(sys.argv[1])
fixtures = Path(sys.argv[2])
candidates = ['corrupt.mpg'] + [f'missing-{index}.mpg' for index in range(2, 10)] + ['clip.mpg']
url = ' '.join(f'&quot;{candidate}&quot;' for candidate in candidates)

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    nested = root / 'nested'
    nested.mkdir()
    (root / 'world.x3d').write_text('''<X3D version="4.0" profile="Full"><Scene>
      <Background skyColor="0 0 0"/><Viewpoint position="0 0 10"/>
      <Inline url='"nested/movie.x3d"'/></Scene></X3D>''')
    (nested / 'movie.x3d').write_text(f'''<X3D version="4.0" profile="Full"><Scene>
      <Shape><Appearance><MovieTexture url="{url}"/></Appearance>
        <IndexedFaceSet coordIndex="0 1 2 3 -1"><Coordinate point="-2 -2 0, 2 -2 0, 2 2 0, -2 2 0"/>
        </IndexedFaceSet></Shape></Scene></X3D>''')
    (nested / 'corrupt.mpg').write_bytes(b'corrupt first candidate')
    (root / 'clip.mpg').write_bytes(b'wrong document directory')
    for name in ['redsquare.m1v', 'red_tone.mpg']:
        shutil.copyfile(fixtures / name, nested / 'clip.mpg')
        output = root / f'{name}.ppm'
        render(renderer, root / 'world.x3d', output)
        width, height, data = pixels(output)
        offset = ((height // 2) * width + width // 2) * 3
        red, green, blue = data[offset:offset + 3]
        assert red > 150 and green < 45 and blue < 45, (name, red, green, blue)
        print(f'{name} tenth candidate rendered red ({red}, {green}, {blue})')
