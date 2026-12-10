"""Render the tenth MovieTexture candidate from an Inline document's directory."""
from pathlib import Path
import shutil
import sys
import tempfile

from gl_test_helpers import pixels, render, software_gl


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


    # Two seconds at 25 fps, red for the first second and blue for the second.
    # Fixture generation:
    # ffmpeg -f lavfi -i color=c=red:s=32x32:r=25:d=1 -f lavfi -i color=c=blue:s=32x32:r=25:d=1
    #   -filter_complex '[0:v][1:v]concat=n=2:v=1:a=0[v]' -map '[v]' -c:v mpeg1video
    #   -g 12 -bf 0 -q:v 3 -f mpeg1video red_then_blue.m1v
    # Remux without re-encoding: ffmpeg -i red_then_blue.m1v -c:v copy -f mpeg red_then_blue.mpg
    child = nested / 'movie.x3d'
    original = child.read_text()
    cases = [
        ('forward Video', 'm1v', '', 'rbb'),
        ('forward Systems', 'mpg', '', 'rbb'),
        ('paused', 'm1v', 'pauseTime="0.5"', 'rrr'),
        ('stopped', 'm1v', 'stopTime="0.75"', 'rrr'),
        ('looping', 'm1v', 'loop="true" speed="2"', 'brb'),
        ('reverse', 'm1v', 'speed="-1"', 'bbr'),
        ('zero', 'm1v', 'speed="0"', 'rrr'),
    ]
    for case, extension, fields, expected in cases:
        shutil.copyfile(fixtures / f'red_then_blue.{extension}', nested / 'clip.mpg')
        out = root / case
        out.mkdir()
        child.write_text(original.replace('<MovieTexture ', f'<MovieTexture {fields} '))
        check = software_gl(
            [str(renderer), '--screenshot', str(out / 'unused.ppm'),
             '--animate', str(out) + '/', '--fps', '2', '--duration', '1.5', str(root / 'world.x3d')],
            check=True, capture_output=True, text=True, timeout=120)
        observed = ''
        for frame in range(1, 4):
            width, height, data = pixels(out / f'frame_{frame:04}.ppm')
            offset = ((height // 2) * width + width // 2) * 3
            red, green, blue = data[offset:offset + 3]
            assert green < 45 and max(red, blue) > 150 and min(red, blue) < 45, (
                case, frame, red, green, blue, check.stderr)
            observed += 'r' if red > blue else 'b'
        assert observed == expected, (case, expected, observed)
        print(f'{case} playback at 0.5, 1.0 and 1.5 seconds rendered {observed}')
