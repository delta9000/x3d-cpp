#!/usr/bin/env python3
"""Make the data files of the example worlds: the scan, the splats, the maps, the film, the sky, the walk's land
and the orrery's pictures.

Usage: python3 apps/browser/worlds/generate.py [NAME...]
NAME is one of volumes, splats, globe, textures, materials, particles, walk and orrery; the default is all of them.
Needs numpy, Pillow, ffmpeg and npm. `globe` fetches the world-atlas package with npm.
"""
import gzip
import json
import math
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ASSETS = ROOT / 'examples/cpu_raster/assets'
LION = ASSETS / 'models/lion_head'


# ---------------------------------------------------------------- volumes: a scan of a person
def volumes():
    """Densities from signed distances in centimetres: air 0, lung, flesh, then bone."""
    nx, ny, nz = 128, 144, 88
    x, y, z = np.meshgrid(np.linspace(-24, 24, nx), np.linspace(0, 54, ny), np.linspace(-15, 18, nz),
                          indexing='ij', sparse=True)
    ax = np.abs(x)  # The body is the same on both sides.

    def ellipsoid(cx, cy, cz, rx, ry, rz, px=ax):
        k = np.sqrt(((px - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 + ((z - cz) / rz) ** 2)
        return (k - 1) * min(rx, ry, rz)

    def capsule(a, b, ra, rb=None, px=ax):
        a, d = np.array(a, float), np.subtract(b, a).astype(float)
        t = np.clip(((px - a[0]) * d[0] + (y - a[1]) * d[1] + (z - a[2]) * d[2]) / (d @ d), 0, 1)
        gap = np.sqrt((px - a[0] - t * d[0]) ** 2 + (y - a[1] - t * d[1]) ** 2 + (z - a[2] - t * d[2]) ** 2)
        return gap - (ra + t * ((rb if rb is not None else ra) - ra))

    def smooth(a, b, k):
        h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
        return b + (a - b) * h - k * h * (1 - h)

    def union(*parts):
        out = parts[0]
        for part in parts[1:]:
            out = np.minimum(out, part)
        return out

    # The skin.
    skin = smooth(ellipsoid(0, 12, 0, 17, 22, 9.5), ellipsoid(0, 0, 0, 15, 16, 9.5), 4)
    skin = smooth(skin, capsule((7, 25, -1), (17, 22.5, -1), 4.6, 4.8), 4)      # shoulders
    skin = smooth(skin, capsule((18.5, 21, -1), (20, -4, 0), 4.2, 3.6), 1.5)    # arms
    skin = smooth(skin, capsule((0, 24, -1), (0, 34, 0.5), 5.6, 5.2), 3)        # neck
    skin = smooth(skin, ellipsoid(0, 44, 0, 7.4, 9, 9.4), 2)                    # head
    skin = smooth(skin, ellipsoid(0, 37, 5, 4.6, 4, 4.4), 3)                    # jaw
    skin = smooth(skin, capsule((0, 43.6, 9), (0, 40.6, 10.9), 0.7, 1.2), 1)    # nose
    skin = smooth(skin, ellipsoid(1.4, 37.6, 9.1, 1.6, 0.7, 0.8), 0.7)          # lips
    skin = np.maximum(skin, -ellipsoid(3, 43, 10.6, 1.7, 1.1, 1.5))             # eye sockets
    skin = smooth(skin, ellipsoid(7.7, 42, -0.6, 0.8, 2.8, 1.8), 0.6)           # ears

    # The bones.
    brain = ellipsoid(0, 45.3, -0.8, 5.9, 6.6, 7.6)
    skull = np.maximum(ellipsoid(0, 45, -0.6, 6.7, 7.5, 8.5), -brain)
    face = ellipsoid(0, 40.5, 5.2, 4.7, 4.4, 3.7)
    skull = smooth(skull, np.maximum(face, -ellipsoid(0, 39.5, 3, 2.6, 3, 4.6)), 0.8)
    skull = np.maximum(skull, -ellipsoid(2.9, 43, 8.4, 1.8, 1.6, 3.2))          # orbits
    skull = np.maximum(skull, -capsule((0, 41.4, 9), (0.6, 39.6, 9.4), 0.5, 0.9))
    skull = np.maximum(skull, -ellipsoid(4.6, 38.2, 5.6, 1.6, 1.1, 3))          # behind the cheek
    skull = union(skull, capsule((4.6, 41, 6.2), (6.3, 41.6, 1), 0.5))          # cheek bones
    jaw = union(capsule((5.6, 40.3, 0.8), (5, 35.6, 2), 0.8), capsule((5, 35.6, 2), (1.6, 34.2, 7.6), 0.95),
                capsule((1.6, 34.2, 7.6), (0, 34.2, 8), 1))
    turn = np.arctan2(ax, z - 3.5)
    teeth = np.maximum(np.abs(np.sqrt(ax ** 2 / 0.75 + (z - 3.5) ** 2) - 4.6) - 0.45, np.abs(y - 36.9) - 1.25)
    teeth = np.maximum(teeth, 0.09 - np.abs(((turn * 6.5) % 1) - 0.5) * 0.7)
    teeth = np.maximum(np.maximum(teeth, turn - 1.3), 0.14 - np.abs(y - 36.9))
    column = np.full((nx, ny, nz), 1e3)
    for i in range(24):                                                         # the spine
        at = 33.6 - (1.5 * i if i < 7 else 10.5 + 1.95 * (i - 7))
        bend = -2.4 - 2.6 * math.sin(min(1, (34 - at) / 26) * math.pi) * 0.9
        half = 0.52 if i < 7 else 0.74
        body = np.maximum(np.sqrt(ax ** 2 + (z - bend) ** 2) - (1.15 if i < 7 else 1.6), np.abs(y - at) - half)
        column = union(column, body, capsule((0, at, bend - 1.5), (0, at - 1.1, bend - 4), 0.42),
                       capsule((0.6, at, bend - 1.5), (2.4, at + 0.3, bend - 2.2), 0.42))
    ribs = np.full((nx, ny, nz), 1e3)
    for i in range(10):                                                         # the ribs
        at, wide = 25.5 - 2.35 * i, 7 + 6.6 * math.sin((i + 1.4) / 10 * math.pi * 0.62)
        deep = 4.8 + 2.6 * math.sin((i + 1) / 10 * math.pi * 0.7)
        round_ = np.arctan2(ax / wide, -(z + 0.3) / deep)                       # 0 at the back, pi in front
        fall = at - 4.6 * np.sin(np.clip(round_, 0, 2.4) / 2.4 * math.pi / 2) + 1.6 * np.clip(round_ - 2.2, 0, 1)
        ring = (np.sqrt((ax / wide) ** 2 + ((z + 0.3) / deep) ** 2) - 1) * deep
        rib = np.sqrt((ring / 0.8) ** 2 + (y - fall) ** 2) - 0.56
        ribs = union(ribs, np.maximum(rib, (round_ - (2.75 if i < 7 else 2.0)) * 5))
    sternum = np.maximum(np.maximum(ax - 1.35, np.abs(z - 5.9 - (20 - y) * 0.09) - 0.45), np.abs(y - 15.5) - 7.2)
    collar = capsule((1.2, 23.6, 5), (9, 25.2, 1.6), 0.62)
    collar = union(collar, capsule((9, 25.2, 1.6), (16, 25.4, -1.5), 0.62))
    blade = np.maximum(ellipsoid(10, 17.5, -7.4, 4.4, 6.6, 0.9), (ax - 10) - (y - 12) * 0.55)
    arm = union(ellipsoid(18, 22.6, -1, 2.3, 2.3, 2.3), capsule((18.4, 21, -1), (20, -4, 0), 1.25, 1.1))
    bones = union(skull, jaw, teeth, column, ribs, sternum, collar, blade, arm)

    # Lungs, heart and windpipe.
    lung = np.maximum(ellipsoid(6, 13.5, -0.2, 4.6, 9.6, 5), -ellipsoid(1.6, 11, 2, 4.4, 5, 3.8, px=x))
    heart = ellipsoid(1.6, 11, 2, 3.7, 4.6, 3.2, px=x)
    pipe = capsule((0, 19, 0.5), (0, 33, 2.2), 0.8)

    def inside(distance, edge):
        return np.clip(0.5 - distance / edge, 0, 1)

    grain = np.random.default_rng(4).normal(0, 1, (nx, ny, nz))
    density = 0.32 * inside(skin, 0.9)
    density += (0.08 - density) * inside(lung, 0.9)
    density += (0.42 - density) * inside(heart, 1.0) + (0.38 - density) * inside(brain, 1.0) * inside(-heart, 1)
    density += (0.02 - density) * inside(pipe, 0.6)
    density = np.maximum(density, 0.9 * inside(bones, 0.8))
    density += grain * 0.008 * (density > 0.03)
    data = (np.clip(density, 0, 1) * 255).astype(np.uint8)
    head = f'NRRD0004\ntype: uint8\ndimension: 3\nsizes: {nx} {ny} {nz}\nencoding: gzip\n\n'
    raw = data.transpose(2, 1, 0).tobytes()
    (HERE / 'volumes/person.nrrd').write_bytes(head.encode() + gzip.compress(raw, 9, mtime=0))


# ---------------------------------------------------------------- splats: the lion as a capture
def splats(count=90000):
    """Samples the lion's surface: a flat splat at each point, with the light of a room baked in."""
    text = (LION / 'lion_head.x3d').read_text()

    def numbers(pattern, width, kind=float):
        return [np.array(m.split(), kind).reshape(-1, width) for m in re.findall(pattern, text)]

    points = numbers(r'<Coordinate point="([^"]*)"', 3)
    normals = numbers(r'<Normal vector="([^"]*)"', 3)
    coords = numbers(r'<TextureCoordinate point="([^"]*)"', 2)
    faces = numbers(r'coordIndex="([^"]*)"', 4, int)
    offsets = np.cumsum([0] + [len(p) for p in points[:-1]])
    face = np.concatenate([f[:, :3] + o for f, o in zip(faces, offsets)])
    p, n, uv = map(np.concatenate, (points, normals, coords))
    a, b, c = (p[face[:, i]] for i in range(3))
    area = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
    rng = np.random.default_rng(7)
    pick = rng.choice(len(face), count, p=area / area.sum())
    u, v = rng.random((2, count))
    flip = u + v > 1
    u[flip], v[flip] = 1 - u[flip], 1 - v[flip]
    weights = np.stack([1 - u - v, u, v], 1)[..., None]
    at, normal, tex = ((q[face[pick]] * weights).sum(1) for q in (p, n, uv))
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    image = np.asarray(Image.open(LION / 'lion_head_diff_1k.jpg').convert('RGB'), float) / 255
    size = image.shape[0]
    column = (tex[:, 0] % 1 * (size - 1)).astype(int)
    row = ((1 - tex[:, 1] % 1) * (size - 1)).astype(int)
    colour = image[row, column] ** 2.2
    light = np.full((count, 3), 0.22) + 0.25 * np.clip(normal[:, 1:2], 0, 1)
    for direction, tint in (((0.55, 0.5, 0.65), (1.5, 1.3, 1.0)), ((-0.8, 0.2, 0.4), (0.35, 0.5, 0.8))):
        direction = np.array(direction) / np.linalg.norm(direction)
        light += np.clip(normal @ direction, 0, 1)[:, None] * tint
    colour = np.clip(colour * light, 0, 1) ** (1 / 2.2)

    # A splat lies flat on the surface: its short axis, z, turns to the normal.
    scale = 4.0                                                                 # metres in the world for one here
    q = np.stack([-normal[:, 1], normal[:, 0], np.zeros(count), 1 + normal[:, 2]], 1)
    q[q[:, 3] < 1e-4] = (1, 0, 0, 0)
    q /= np.linalg.norm(q, axis=1, keepdims=True)
    wide = math.sqrt(area.sum() / count) * 0.62 * scale
    widths = np.stack([rng.uniform(0.8, 1.3, count) * wide, rng.uniform(0.8, 1.3, count) * wide,
                       np.full(count, wide * 0.12)], 1)
    order = np.lexsort((at[:, 0], at[:, 2], np.round(at[:, 1], 2)))             # packs better
    bits = 12
    fixed = np.round(at * scale * (1 << bits)).astype(np.int32)

    def byte(values):
        return np.clip(np.round(values), 0, 255).astype(np.uint8)[order].tobytes()

    body = struct.pack('<IIIBBBB', 0x5053474E, 2, count, 0, bits, 0, 0)
    body += (fixed[order].reshape(-1, 1).astype('<i4').view(np.uint8).reshape(-1, 4)[:, :3]).tobytes()
    body += byte(np.full(count, 0.93 * 255))
    body += byte(((colour - 0.5) / 0.2820948 * 0.15 + 0.5) * 255)
    body += byte((np.log(widths) + 10) * 16)
    body += byte(q[:, :3] * 127.5 + 127.5)
    (HERE / 'splats/lion.spz').write_bytes(gzip.compress(body, 9, mtime=0))


# ---------------------------------------------------------------- globe: maps from Natural Earth
def globe():
    with tempfile.TemporaryDirectory() as folder:
        subprocess.run(['npm', 'pack', '--silent', 'world-atlas@2.0.2'], cwd=folder, check=True)
        subprocess.run(['tar', 'xf', 'world-atlas-2.0.2.tgz'], cwd=folder, check=True)
        atlas = json.loads((Path(folder) / 'package/countries-50m.json').read_text())
    grow, origin = np.array(atlas['transform']['scale']), np.array(atlas['transform']['translate'])
    arcs = [np.cumsum(np.array(arc), 0) * grow + origin for arc in atlas['arcs']]
    width, over = 2048, 2
    big = (width * over, width * over // 2)

    def rings(indices):
        """The ring, without jumps at the date line, and its copies a turn to each side."""
        line = np.concatenate([arcs[i] if i >= 0 else arcs[~i][::-1] for i in indices])
        lon, lat = np.unwrap(line[:, 0], period=360), line[:, 1]
        around = abs(lon[-1] - lon[0]) > 180                                    # Antarctica goes round the pole
        if around:
            lon, lat = np.append(lon, [lon[-1], lon[0]]), np.append(lat, [-90, -90])
        for turn in (-360, 0, 360):
            across = (lon + turn + 180) / 360 * big[0]
            yield around, list(zip(across, (90 - lat) / 180 * big[1]))

    land = Image.new('L', big)
    borders = Image.new('L', big)
    draw, lines = ImageDraw.Draw(land), ImageDraw.Draw(borders)
    for country in atlas['objects']['countries']['geometries']:
        shapes = country.get('arcs', [])
        for shape in shapes if country['type'] == 'MultiPolygon' else [shapes]:
            for i, part in enumerate(shape):
                for around, corners in rings(part):
                    draw.polygon(corners, fill=0 if i and not around else 255)
                    lines.line(corners, fill=255, width=3)
    lat = np.linspace(90, -90, big[1])[:, None]
    lon = np.linspace(-180, 180, big[0])[None]

    def blend(stops):
        keys = [s[0] for s in stops]
        return np.stack([np.interp(np.abs(lat), keys, [s[1][i] for s in stops]) for i in range(3)], -1)

    # Colours by latitude, with the deserts by hand. Not a survey.
    ground = np.repeat(blend([(0, (52, 98, 46)), (12, (84, 116, 56)), (22, (168, 146, 92)), (32, (142, 134, 84)),
                              (45, (92, 122, 64)), (58, (74, 104, 66)), (68, (134, 138, 118)), (76, (236, 240, 244)),
                              (90, (248, 250, 252))]), big[0], 1)
    for clat, clon, rlat, rlon, colour in ((23, 12, 11, 34, (206, 178, 118)), (24, 47, 10, 12, (208, 176, 112)),
                                           (-25, 133, 9, 15, (184, 124, 74)), (42, 88, 7, 26, (190, 166, 118)),
                                           (72, -40, 12, 17, (242, 245, 248)), (-4, -62, 13, 14, (40, 92, 40)),
                                           (0, 22, 8, 12, (44, 94, 42)), (0, 113, 9, 14, (44, 96, 44)),
                                           (-23, 21, 6, 6, (176, 146, 92)), (34, -111, 7, 9, (170, 134, 90))):
        near = np.exp(-(((lat - clat) / rlat) ** 2 + ((lon - clon) / rlon) ** 2) ** 1.5)[..., None]
        ground = ground * (1 - near) + np.array(colour) * near
    ground = np.where((lat < -62)[..., None], np.array((244, 247, 250)), ground)
    sea = np.repeat(blend([(0, (18, 62, 112)), (45, (14, 48, 94)), (75, (32, 72, 112)), (90, (70, 110, 140))]), big[0], 1)
    shelf = np.asarray(land.filter(ImageFilter.GaussianBlur(14)), float)[..., None] / 255
    sea = sea + shelf * np.array((10, 44, 48))
    mask = np.asarray(land, float)[..., None] / 255
    edge = np.asarray(borders, float)[..., None] / 255 * 0.35
    picture = (sea * (1 - mask) + ground * mask) * (1 - edge * mask) + 40 * edge * mask
    picture = Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8)).resize((width, width // 2), Image.LANCZOS)
    picture.save(HERE / 'globe/earth.jpg', quality=86)


# ---------------------------------------------------------------- textures: a film and a test card
def textures():
    size, frames = (320, 240), 150
    face = str(ROOT / 'third_party/fonts/LiberationSans-Regular.ttf')
    x, y = np.meshgrid(np.linspace(-4 / 3, 4 / 3, size[0]), np.linspace(-1, 1, size[1]))
    radius, angle = np.hypot(x, y), np.arctan2(x, -y) % math.tau
    command = ['ffmpeg', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '320x240', '-r', '25',
               '-i', '-', '-c:v', 'mpeg1video', '-b:v', '900k', '-g', '15', '-f', 'mpeg', str(HERE / 'textures/leader.mpg')]
    film = subprocess.Popen(command, stdin=subprocess.PIPE)
    for frame in range(frames):
        second, part = divmod(frame / 25, 1)
        grey = 178 + 26 * np.cos(radius * 1.4)
        grey = np.where(angle < part * math.tau, grey - 62, grey)               # the hand that goes round
        for ring in (0.62, 0.8):
            grey = np.where(np.abs(radius - ring) < 0.012, 245, grey)
        grey = np.where((np.abs(x) < 0.006) | (np.abs(y) < 0.006), 40, grey)
        warm = np.stack([grey, grey * 0.95, grey * 0.82], -1)
        picture = Image.fromarray(np.clip(warm, 0, 255).astype(np.uint8))
        draw = ImageDraw.Draw(picture)
        text = str(6 - int(second))
        draw.text((160, 120), text, font=ImageFont.truetype(face, 130), fill=(28, 26, 24), anchor='mm')
        film.stdin.write(picture.tobytes())
    film.stdin.close()
    if film.wait():
        raise SystemExit('ffmpeg failed')

    # Planks: the colour, and the bumps as a normal map.
    rng = np.random.default_rng(3)
    n = 512
    v, u = np.mgrid[0:n, 0:n] / n
    plank = (v * 6).astype(int)
    shift = rng.random(6)[plank]
    noise = np.zeros((n, n))
    for octave in range(5):
        cells = rng.random((3 * 2 ** octave, 2 ** octave + 1))
        cells = np.concatenate([cells[:, :-1], cells[:, :1]], 1)
        layer = Image.fromarray(cells).resize((n, n), Image.BICUBIC)
        noise += np.asarray(layer) / 2 ** octave
    grain = np.sin((v * 90 + noise * 9 + shift * 40))
    gap = np.minimum((v * 6) % 1, 1 - (v * 6) % 1)
    joint = np.abs(((u + shift) % 1) - 0.5)
    groove = np.clip(np.minimum(gap / 0.035, joint / 0.005), 0, 1)
    tone = (0.72 + 0.1 * grain + 0.2 * (shift - 0.5)) * (0.35 + 0.65 * groove)
    colour = tone[..., None] * np.array((178, 122, 74))
    Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8)).save(HERE / 'textures/planks.jpg', quality=85)
    height = groove * 6 + grain * 0.35
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / 2
    dy = (np.roll(height, 1, 0) - np.roll(height, -1, 0)) / 2                   # rows go down, t goes up
    normal = np.stack([-dx, -dy, np.ones_like(dx) * 1.6], -1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    Image.fromarray(np.round(normal * 127.5 + 127.5).astype(np.uint8)).save(HERE / 'textures/planks-normal.jpg', quality=90)


# ---------------------------------------------------------------- materials: the sky
def materials():
    for side in ('front', 'back', 'left', 'right', 'top', 'bottom'):
        picture = Image.open(ASSETS / f'skybox/suburban_garden/{side}.png').convert('RGB')
        picture.resize((768, 768), Image.LANCZOS).save(HERE / f'materials/{side}.jpg', quality=84)


# ---------------------------------------------------------------- particles: a soft round spot
def particles():
    y, x = np.mgrid[-1:1:64j, -1:1:64j]
    alpha = np.clip(1 - np.hypot(x, y), 0, 1) ** 1.5
    picture = np.stack([np.full_like(alpha, 255)] * 3 + [alpha * 255], -1)
    Image.fromarray(picture.astype(np.uint8)).save(HERE / 'particles/puff.png')


# ---------------------------------------------------------------- walk: hills round a clearing, and trees
def walk():
    n, step = 65, 2.5
    axis = (np.arange(n) - n // 2) * step
    x, z = np.meshgrid(axis, axis)
    far = np.hypot(x, z)
    way = 2.2 * np.sin(z / 9)  # The path, from the house to the front.
    hills = (4.2 * np.sin(x / 13 + 0.7) * np.cos(z / 15 - 0.4) + 2.4 * np.sin(x / 6.1 - z / 8.3) + 5)
    rise = np.clip((far - 14) / 46, 0, 1) ** 1.4
    valley = 1 - 0.8 * np.exp(-((x - way) / 9) ** 2) * (z > 0)
    height = np.round(rise * valley * (hills + 9 * np.clip((far - 45) / 40, 0, 1)), 2)
    rng = np.random.default_rng(4)
    grass = np.array([0.17, 0.31, 0.08]) + rng.uniform(-0.025, 0.025, (n, n, 1)) + rise[..., None] * [0.06, 0.02, 0.03]
    path = (z > 2) & (np.abs(x - way * (z > 12)) < 1.3)
    grass[path] = [0.45, 0.36, 0.24]
    near = slice(n // 2 - 5, n // 2 + 6)  # What the sun's shadows fall on, 12.5 metres each way.

    def ground(px, pz):
        """The lowest corner of the square under a tree, so that no trunk ends in the air."""
        i, j = int((px - axis[0]) // step), int((pz - axis[0]) // step)
        return height[j:j + 2, i:i + 2].min()

    firs = []
    while len(firs) < 150:
        r, a = rng.uniform(11, 62), rng.uniform(0, 2 * math.pi)
        px, pz = r * math.sin(a), r * math.cos(a)
        if pz > 0 and abs(px - 2.2 * math.sin(pz / 9)) < 4 or any(math.hypot(px - q[0], pz - q[1]) < 2.4 for q in firs):
            continue
        firs.append((px, pz))

    def write(name, title, heights, colours, firs):
        side, start = len(heights), -(len(heights) // 2) * step
        trees = ''.join(
            f'''    <ProtoInstance name="Fir"><fieldValue name="translation" value="{px:.2f} {ground(px, pz):.2f} {pz:.2f}"/>'''
            f'''<fieldValue name="rotation" value="0 1 0 {rng.uniform(0, 6):.1f}"/>'''
            f'''<fieldValue name="scale" value="{wide:.2f} {wide * rng.uniform(0.95, 1.3):.2f} {wide:.2f}"/></ProtoInstance>\n'''
            for (px, pz), wide in ((fir, rng.uniform(0.8, 1.5)) for fir in firs))
        (HERE / 'walk' / name).write_text(f'''<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Full" version="4.0">
  <head>
    <meta name="title" content="{title}"/>
    <meta name="generator" content="generate.py"/>
  </head>
  <Scene>
    <ExternProtoDeclare name="Fir" url='"tree.x3d#Fir"'>
      <field name="translation" type="SFVec3f" accessType="initializeOnly"/>
      <field name="rotation" type="SFRotation" accessType="initializeOnly"/>
      <field name="scale" type="SFVec3f" accessType="initializeOnly"/>
    </ExternProtoDeclare>
    <Transform translation="{start:g} 0 {start:g}">
      <Shape>
        <Appearance><PhysicalMaterial metallic="0" roughness="1"/></Appearance>
        <ElevationGrid xDimension="{side}" zDimension="{side}" xSpacing="{step}" zSpacing="{step}" creaseAngle="3.2"
          height="{' '.join(f'{h:g}' for h in heights.flat)}">
          <Color color="{', '.join('%.2f %.2f %.2f' % tuple(c) for c in colours.reshape(-1, 3))}"/>
        </ElevationGrid>
      </Shape>
    </Transform>
{trees}  </Scene>
</X3D>
''')

    half = 5 * step
    write('near.x3d', 'The ground round the house', height[near, near], grass[near, near],
          [f for f in firs if max(map(abs, f)) < half - 1])
    under = height.copy()  # The hills go on below the ground round the house.
    under[near, near][1:-1, 1:-1] -= 3
    write('far.x3d', 'The hills', under, grass, [f for f in firs if max(map(abs, f)) >= half - 1])


# ---------------------------------------------------------------- orrery: a floor, a ceiling, planets and a hall to mirror
def orrery():
    out = HERE / 'orrery'
    out.mkdir(exist_ok=True)
    rng = np.random.default_rng(1781)
    serif = ImageFont.truetype('DejaVuSerif-Bold.ttf', 64)

    def cloud(height, width, first=4, octaves=5):
        """Smooth noise in 0..1 that joins up at the left and right edges."""
        total = np.zeros((height, width), np.float32)
        for octave in range(octaves):
            cells = first * 2 ** octave
            grid = rng.random((max(cells // 2, 2), cells), dtype=np.float32)
            grid = np.concatenate([grid, grid[:, :2]], axis=1)
            wide = Image.fromarray(grid, mode='F').resize((width * (cells + 2) // cells, height), Image.BICUBIC)
            total += np.asarray(wide)[:, :width] / 2 ** octave
        return (total - total.min()) / (total.max() - total.min())

    def ramp(value, *stops):
        """Colours along a 0..1 value: stops are (place, (r, g, b))."""
        places = [place for place, _ in stops]
        return np.stack([np.interp(value, places, [colour[k] for _, colour in stops]) for k in range(3)], axis=-1)

    def save(picture, name, quality=86):
        Image.fromarray(np.clip(picture, 0, 255).astype(np.uint8)).save(out / name, quality=quality)

    # The planets, as painted globes: longitude across, latitude down.
    height, width = 256, 512
    latitude = np.linspace(-1, 1, height, dtype=np.float32)[:, None]
    rough = cloud(height, width)
    save(ramp(rough, (0, (92, 84, 78)), (0.5, (150, 140, 128)), (1, (196, 186, 170)))
         - 60 * (cloud(height, width, 16, 3) > 0.72)[..., None], 'mercury.jpg')
    save(ramp(cloud(height, width, 2) * 0.6 + 0.4 * (0.5 + 0.5 * np.sin(latitude * 9 + rough * 5)),
              (0, (176, 120, 52)), (0.5, (226, 180, 96)), (1, (250, 232, 176))), 'venus.jpg')
    land = cloud(height, width, 3)
    mars = ramp(land, (0, (104, 48, 30)), (0.45, (178, 84, 44)), (1, (226, 150, 96)))
    cap = np.clip((np.abs(latitude) - 0.86 + 0.08 * (rough - 0.5)) * 30, 0, 1)[..., None]
    save(mars * (1 - cap) + 240 * cap, 'mars.jpg')
    save(ramp(cloud(height, width, 6, 4), (0, (88, 86, 84)), (1, (214, 210, 202)))
         - 50 * (cloud(height, width, 12, 3) > 0.7)[..., None], 'moon.jpg')
    swirl = cloud(height, width, 6, 4) - 0.5
    bands = 0.5 + 0.5 * np.sin(latitude * 13 + swirl * 2.4 + 0.6 * np.sin(latitude * 31))
    jupiter = ramp(bands, (0, (150, 92, 56)), (0.5, (214, 170, 124)), (1, (244, 228, 200)))
    lon = np.linspace(0, 1, width, dtype=np.float32)[None, :]
    spot = np.exp(-(((lon - 0.3) / 0.05) ** 2 + ((latitude + 0.36) / 0.11) ** 2))[..., None]
    save(jupiter * (1 - spot) + np.array([186, 70, 40]) * spot, 'jupiter.jpg')
    save(ramp(0.5 + 0.5 * np.sin(latitude * 10 + swirl * 0.8), (0, (188, 156, 104)), (1, (240, 218, 168))), 'saturn.jpg')
    # Saturn's rings, seen from above: the planet's place is the hole in the middle.
    side = 128
    y, x = np.mgrid[-1:1:side * 1j, -1:1:side * 1j]
    place = np.clip((np.hypot(x, y) - 0.59) / 0.41, 0, 1)
    density = np.clip(0.55 + 0.35 * np.sin(place * 40) + 0.2 * np.sin(place * 97), 0, 1)
    density *= 1 - np.exp(-((place - 0.62) / 0.035) ** 2)  # the gap
    density *= np.clip(place * 12, 0, 1) * np.clip((1 - place) * 12, 0, 1)
    rings = np.zeros((side, side, 4), np.uint8)
    rings[..., :3] = ramp(density, (0, (150, 124, 90)), (1, (236, 214, 170)))
    rings[..., 3] = density * 235
    Image.fromarray(rings, 'RGBA').save(out / 'rings.png')

    # The floor: marble with a compass and rings of brass let into it.
    side = 1536
    y, x = np.mgrid[-1:1:side * 1j, -1:1:side * 1j].astype(np.float32)
    radius, turn = np.hypot(x, y), np.arctan2(y, x)
    veins = np.abs(np.sin((cloud(side, side, 3, 6) * 9 + x * 2 + y)))[..., None] ** 0.35
    pale = np.array([214, 208, 196]) * (0.82 + 0.18 * veins)
    dark = np.array([46, 58, 66]) * (0.7 + 0.3 * veins)
    red = np.array([126, 56, 44]) * (0.75 + 0.25 * veins)
    brass = np.array([196, 150, 70], np.float32)
    floor = pale.copy()
    wedge = (np.floor(turn / (math.pi / 12)) % 2 == 0)
    floor = np.where(((radius > 0.62) & (radius < 0.84) & wedge)[..., None], dark, floor)
    floor = np.where((radius > 0.9)[..., None], dark, floor)
    # A star of sixteen points round the plinth: long ones to the four winds.
    for points, reach, waist, colour in ((16, 0.36, 0.2, dark), (8, 0.46, 0.17, red), (4, 0.58, 0.14, dark)):
        part = (turn + math.pi / points) % (2 * math.pi / points) - math.pi / points
        edge = waist + (reach - waist) * (1 - np.abs(part) / (math.pi / points)) ** 1.6
        floor = np.where((radius < edge)[..., None], colour, floor)
    for at, wide in ((0.2, 0.006), (0.6, 0.007), (0.62, 0.004), (0.84, 0.004), (0.86, 0.007), (0.9, 0.006)):
        floor = np.where((np.abs(radius - at) < wide)[..., None], brass, floor)
    save(floor, 'floor.jpg', 84)

    # The ceiling, seen from below: night blue, gilded stars and made-up constellations.
    side = 1024
    sky = Image.new('RGB', (side, side), (9, 16, 44))
    draw = ImageDraw.Draw(sky)
    gold, mid = (232, 190, 96), side / 2
    for band in range(60):  # paler toward the rim
        r = mid * (1 - band / 200)
        draw.ellipse((mid - r, mid - r, mid + r, mid + r), fill=(9 + band // 8, 16 + band // 5, 44 + band // 2))

    def star(px, py, size):
        tips = [(px + (size if k % 2 == 0 else size * 0.4) * math.sin(k * math.pi / 4),
                 py - (size if k % 2 == 0 else size * 0.4) * math.cos(k * math.pi / 4)) for k in range(8)]
        draw.polygon(tips, fill=gold)

    for _ in range(420):
        r, a = mid * 0.93 * math.sqrt(rng.random()), rng.uniform(0, 2 * math.pi)
        px, py, size = mid + r * math.cos(a), mid + r * math.sin(a), rng.uniform(0.8, 2.2)
        draw.ellipse((px - size, py - size, px + size, py + size), fill=(214, 200, 160))
    for _ in range(11):
        r, a = mid * rng.uniform(0.2, 0.8), rng.uniform(0, 2 * math.pi)
        figure = [(mid + r * math.cos(a), mid + r * math.sin(a))]
        for _ in range(int(rng.integers(3, 7))):
            step, way = rng.uniform(40, 90), rng.uniform(0, 2 * math.pi)
            figure.append((figure[-1][0] + step * math.cos(way), figure[-1][1] + step * math.sin(way)))
        draw.line(figure, fill=(150, 124, 70), width=2)
        for px, py in figure:
            star(px, py, rng.uniform(6, 11))
    for r, wide in ((0.985, 14), (0.93, 3), (0.12, 4)):
        draw.ellipse((mid - mid * r, mid - mid * r, mid + mid * r, mid + mid * r), outline=gold, width=wide)
    star(mid, mid, 44)
    sky.save(out / 'ceiling.jpg', quality=86)

    # The ring of months round the planets: brass, with a mark for each of 360 degrees.
    side = 1024
    ring = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    draw = ImageDraw.Draw(ring)
    mid = side / 2
    draw.ellipse((0, 0, side - 1, side - 1), fill=(214, 170, 86, 255))
    ink = (48, 30, 12, 255)
    for degree in range(360):
        a, deep = math.radians(degree), 0.965 if degree % 5 else 0.945 if degree % 30 else 0.9
        draw.line([(mid + mid * 0.995 * math.cos(a), mid + mid * 0.995 * math.sin(a)),
                   (mid + mid * deep * math.cos(a), mid + mid * deep * math.sin(a))], fill=ink, width=2 if degree % 30 else 5)
    for r in (0.995, 0.9):
        draw.ellipse((mid - mid * r, mid - mid * r, mid + mid * r, mid + mid * r), outline=ink, width=3)
    for month, name in enumerate('I II III IV V VI VII VIII IX X XI XII'.split()):
        label = Image.new('RGBA', (220, 80), (0, 0, 0, 0))
        ImageDraw.Draw(label).text((110, 40), name, font=serif.font_variant(size=40), fill=ink, anchor='mm')
        a = math.radians(month * 30 + 15)
        label = label.rotate(-math.degrees(a) - 90, expand=True, resample=Image.BICUBIC)
        px, py = mid + mid * 0.918 * math.cos(a), mid + mid * 0.918 * math.sin(a)
        ring.alpha_composite(label, (round(px - label.width / 2), round(py - label.height / 2)))
    ring.convert('RGB').save(out / 'months.jpg', quality=88)

    # What the metal mirrors: a dim hall, a night-blue dome and twelve candles. Six pictures, each 96 pixels square.
    side = 96
    a, b = np.meshgrid(np.linspace(-1, 1, side, dtype=np.float32), np.linspace(1, -1, side, dtype=np.float32))
    one = np.ones_like(a)
    faces = {'right': (one, b, -a), 'left': (-one, b, a), 'top': (a, one, -b), 'bottom': (a, -one, b),
             'front': (a, b, -one), 'back': (-a, b, one)}
    for name, (dx, dy, dz) in faces.items():
        length = np.sqrt(dx * dx + dy * dy + dz * dz)
        up, around = np.arcsin(dy / length), np.arctan2(dz, dx)
        dome = ramp(up, (0.5, (40, 52, 96)), (1.57, (10, 16, 44)))
        wall = ramp(up, (-0.25, (60, 44, 30)), (0.5, (122, 96, 72)))
        ground = ramp(up, (-1.57, (150, 120, 84)), (-0.25, (64, 56, 48)))
        picture = np.where((up > 0.5)[..., None], dome, np.where((up > -0.25)[..., None], wall, ground))
        nearest = (around + math.pi / 12) % (math.pi / 6) - math.pi / 12
        flame = np.exp(-((nearest / 0.07) ** 2 + ((up - 0.12) / 0.1) ** 2))[..., None]
        save(picture + flame * np.array([900, 620, 260]), f'hall-{name}.jpg', 88)


if __name__ == '__main__':
    makers = {'volumes': volumes, 'splats': splats, 'globe': globe, 'textures': textures, 'materials': materials,
              'particles': particles, 'walk': walk, 'orrery': orrery}
    for name in sys.argv[1:] or makers:
        makers[name]()
        for path in sorted((HERE / name).iterdir()):
            print(f'{path.relative_to(HERE)}: {path.stat().st_size // 1024} KiB')
