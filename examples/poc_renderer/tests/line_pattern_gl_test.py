"""Headless GL regression for LineProperties.linetype (§12.4.4 Table 12.3).

Lines and a circle face the camera. Each is walked in pixels and its dashes are
measured or counted. The circle has 64 segments, each shorter than a dash, so a
pattern that started again at every segment would leave no gap.
"""
import itertools
import math
import pathlib
import sys
import tempfile
from gl_test_helpers import render as render_gl, pixels

renderer = pathlib.Path(sys.argv[1])
DISTANCE = 10.0
TAN = math.tan(math.pi / 8)  # default fieldOfView
RADIUS = 2.0
CIRCLE = f'<Circle2D radius="{RADIUS}"/>'
PATTERNS = {2: (8, 4), 3: (2, 3), 4: (8, 3, 2, 3), 5: (8, 3, 2, 3, 2, 3)}


def line(points, normals=''):
    return f'''<IndexedLineSet coordIndex="0 1 -1"><Coordinate point="{points}"/>
{normals}</IndexedLineSet>'''


LINE = line('-3 0 0 3 0 0')
LIT = line('-3 0 0 3 0 0', '<Normal vector="0 0 1 0 0 1"/>')
PASSING = line('-3 0 0 5 0 20')  # ends behind the camera


def picture(tmp, geometry, linetype, width=1):
    """A test of whether anything is drawn within a pixel of (x, y) from the
    centre, the picture's width, and the pixels in a unit at z = 0."""
    scene, output = tmp / 'scene.x3d', tmp / 'scene.ppm'
    scene.write_text(f'''<X3D profile="Full" version="4.0"><Scene>
<Background skyColor="0 0 0"/><Viewpoint position="0 0 {DISTANCE}"/>
<Shape><Appearance><Material diffuseColor="1 1 1" emissiveColor="1 1 1"/>
<LineProperties linetype="{linetype}" linewidthScaleFactor="{width}"/></Appearance>
{geometry}</Shape></Scene></X3D>''')
    render_gl(renderer, scene, output)
    w, h, data = pixels(output)

    def lit(x, y, across=1):
        column, row = w // 2 + round(x), h // 2 - round(y)
        return any(data[(r * w + c) * 3] > 100 for r in range(row - 1, row + 2)
                   for c in range(column - across, column + across + 1)
                   if 0 <= r < h and 0 <= c < w)
    return lit, w, h / 2 / DISTANCE / TAN


def runs(tmp, geometry, linetype, width=1):
    """The lengths of the dashes and gaps along the middle row, without the
    background at both ends and the last run, which the line's end cuts."""
    lit, w, _ = picture(tmp, geometry, linetype, width)
    row = [lit(x, 0, across=0) for x in range(-(w // 2), w - w // 2)]
    return [len(list(group)) for _, group in itertools.groupby(row)][1:-2]


def check(measured, pattern):
    assert len(measured) > 10, measured
    assert all(abs(a - b) <= 1 for a, b in zip(measured, itertools.cycle(pattern))), (
        pattern, measured)


with tempfile.TemporaryDirectory() as folder:
    tmp = pathlib.Path(folder)
    for linetype, pattern in PATTERNS.items():
        check(runs(tmp, LINE, linetype), pattern)
    check(runs(tmp, LIT, 4), PATTERNS[4])
    check(runs(tmp, LINE, 2, width=3), (24, 12))
    # The runs are as long where the line comes towards the camera.
    check(runs(tmp, PASSING, 2), PATTERNS[2])
    # A linetype that is not supported draws solid (one run, cut by the end).
    for linetype in (1, 9):
        assert runs(tmp, LINE, linetype) == [], linetype

    lit, _, scale = picture(tmp, CIRCLE, 2)
    around = 2 * math.pi * RADIUS * scale
    steps = 4 * round(around)
    walk = [lit(RADIUS * scale * math.cos(a), RADIUS * scale * math.sin(a))
            for a in (2 * math.pi * k / steps for k in range(steps))]
    dashes = sum(on and not before for before, on in zip([walk[-1], *walk], walk))
    assert abs(dashes - around / 12) <= 2, (dashes, around / 12)
print('line patterns ok')
