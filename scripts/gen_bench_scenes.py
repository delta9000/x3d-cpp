#!/usr/bin/env python3
"""Write the benchmark scenes for x3d_cave_bench and the wgpu host.

Every scene is a pure function of its name and seed: the same arguments write
byte-identical files. See docs/wiki/reference/benchmarks.md.

    python3 scripts/gen_bench_scenes.py OUT_DIR [SCENE ...]

Scenes (all by default):

  city100     10,000 primitive Shapes on a 100 x 100 grid, no ROUTEs
  lodfield60  3,600 three-level LODs on a 60 x 60 grid along the walk
  animated50  same 50 x 50 workload as b10
  b10         2,500 Boxes, each animated by its own looping TimeSensor and
              five-key Position/Orientation interpolators
  tracks50    2,500 Boxes in turn animated by ScalarInterpolator,
              ColorInterpolator, SplinePositionInterpolator, EaseInEaseOut and
              scale tracks on 20 clocks, plus 250 IntegerSequencer and
              IntegerTrigger pairs
  cad300      300 IndexedFaceSets of 20k-60k triangles (noise-displaced
              grids), creaseAngle 0.5, half with per-vertex colorIndex
              into a 16-colour palette, every third a USE under another
              Transform, Groups six deep;
              about 240 MB, under the default 256 MiB ParseLimits input cap
  deep6x5     six Transform levels, five branches per level, 15,625 Boxes
  inline80    80 Inlines over 20 child files (inline80/child_NN.x3d), each
              child 50-200 Shapes, Viewpoints and an animated ROUTE
  shadows     900 primitive Shapes on a floor, lit by a DirectionalLight that
              casts their shadows
  lines       one LineSet of 300 polylines with 1,000 points each
  splats      200,000 Gaussian splats in one set
"""

from __future__ import annotations

import argparse
import math
import random
import sys
from collections.abc import Callable, Iterator
from pathlib import Path

HEAD = "<?xml version='1.0' encoding='UTF-8'?>\n<X3D profile='Immersive' version='4.0'>\n<Scene>\n"
TAIL = "</Scene>\n</X3D>\n"
PRIMITIVES = ("<Box size='1 1 1'/>", "<Sphere radius='0.5'/>", "<Cone bottomRadius='0.5' height='1'/>",
              "<Cylinder radius='0.5' height='1'/>")


def f(v: float, digits: int = 4) -> str:
    """Fixed-precision float text, without a negative zero."""
    s = f"{v:.{digits}f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def colour(rng: random.Random) -> str:
    return " ".join(f(0.2 + 0.8 * rng.random()) for _ in range(3))


def city(n: int = 100, seed: int = 100) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    span = 2.0 * (n - 1)
    yield f"<Viewpoint position='{f(span / 2)} 30 {f(span + 40)}' orientation='1 0 0 -0.4'/>\n"
    for i in range(n):
        for j in range(n):
            h = 0.5 + 4 * rng.random()
            yield (f"<Transform translation='{f(2 * i)} {f(h / 2)} {f(-2 * j)}' scale='1 {f(h)} 1'>"
                   f"<Shape><Appearance><Material diffuseColor='{colour(rng)}'/></Appearance>"
                   f"{PRIMITIVES[(i + j) % 4]}</Shape></Transform>\n")
    yield TAIL


def lodfield(n: int = 60, seed: int = 60) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    # x3d_cave_bench walks the head along the bound Viewpoint's -Z through the field.
    yield f"<Viewpoint position='{f(1.5 * (n - 1))} 1.6 5'/>\n"
    for i in range(n):
        for j in range(n):
            c = colour(rng)
            yield (f"<Transform translation='{f(3 * i)} 0.5 {f(-3 * j)}'><LOD range='8 24'>"
                   f"<Shape><Appearance><Material diffuseColor='{c}'/></Appearance>"
                   f"<Sphere radius='0.5'/></Shape>"
                   f"<Shape><Appearance><Material diffuseColor='{c}'/></Appearance>"
                   f"<Box size='1 1 1'/></Shape>"
                   f"<Group/></LOD></Transform>\n")
    yield TAIL


def b10(n: int = 50, seed: int = 10) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    yield f"<Viewpoint position='{f(n - 1)} {f(n - 1)} {f(3 * n)}'/>\n"
    keys = "0 0.25 0.5 0.75 1"
    for k in range(n * n):
        x, z = 2 * (k % n), -2 * (k // n)
        pos = ", ".join(f"{f(x)} {f(rng.uniform(0, 2))} {f(z)}" for _ in range(4))
        rot = ", ".join(f"0 1 0 {f(a * math.pi / 2)}" for a in range(4))
        yield (f"<Transform DEF='T{k}' translation='{f(x)} 0 {f(z)}'>"
               f"<Shape><Appearance><Material diffuseColor='{colour(rng)}'/></Appearance>"
               f"<Box size='1 1 1'/></Shape></Transform>\n"
               f"<TimeSensor DEF='C{k}' loop='true' cycleInterval='{f(2 + 0.01 * k)}'/>\n"
               f"<PositionInterpolator DEF='P{k}' key='{keys}' keyValue='{pos}, {pos.split(', ')[0]}'/>\n"
               f"<OrientationInterpolator DEF='O{k}' key='{keys}' keyValue='{rot}, 0 1 0 0'/>\n"
               f"<ROUTE fromNode='C{k}' fromField='fraction_changed' toNode='P{k}' toField='set_fraction'/>\n"
               f"<ROUTE fromNode='C{k}' fromField='fraction_changed' toNode='O{k}' toField='set_fraction'/>\n"
               f"<ROUTE fromNode='P{k}' fromField='value_changed' toNode='T{k}' toField='set_translation'/>\n"
               f"<ROUTE fromNode='O{k}' fromField='value_changed' toNode='T{k}' toField='set_rotation'/>\n")
    yield TAIL


def tracks(n: int = 50, seed: int = 11) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    yield f"<Viewpoint position='{f(n - 1)} {f(n - 1)} {f(3 * n)}'/>\n"
    for c in range(20):
        yield f"<TimeSensor DEF='C{c}' loop='true' cycleInterval='{f(3 + 0.1 * c)}'/>\n"
    keys = "0 0.25 0.5 0.75 1"
    for k in range(n * n):
        x, z, kind = 2 * (k % n), -2 * (k // n), k % 5
        triples = [" ".join(f(rng.uniform(0.2, 1)) for _ in range(3)) for _ in range(4)]
        path = ", ".join([*triples, triples[0]])
        yield (f"<Transform translation='{f(x)} 0 {f(z)}'><Transform DEF='T{k}'>"
               f"<Shape><Appearance><Material DEF='M{k}' diffuseColor='{colour(rng)}'/></Appearance>"
               f"<Box size='1 1 1'/></Shape></Transform></Transform>\n")
        source, node, sink = f"C{k % 20}' fromField='fraction_changed", "PositionInterpolator", f"T{k}' toField='translation"
        if kind == 0:
            node, path, sink = "ScalarInterpolator", "0 0.2 0.5 0.2 0", f"M{k}' toField='transparency"
        elif kind == 1:
            node, sink = "ColorInterpolator", f"M{k}' toField='diffuseColor"
        elif kind == 2:
            node = "SplinePositionInterpolator"
        elif kind == 3:
            yield (f"<EaseInEaseOut DEF='E{k}' key='0 1' easeInEaseOut='0 0.5, 0.5 0'/>\n"
                   f"<ROUTE fromNode='{source}' toNode='E{k}' toField='set_fraction'/>\n")
            source = f"E{k}' fromField='modifiedFraction_changed"
        else:
            sink = f"T{k}' toField='scale"
        yield (f"<{node} DEF='I{k}' key='{keys}' keyValue='{path}'/>\n"
               f"<ROUTE fromNode='{source}' toNode='I{k}' toField='set_fraction'/>\n"
               f"<ROUTE fromNode='I{k}' fromField='value_changed' toNode='{sink}'/>\n")
    for k in range(n * n // 10):
        yield (f"<IntegerSequencer DEF='S{k}' key='0 0.5' keyValue='0 1'/><IntegerTrigger DEF='G{k}'/>\n"
               f"<ROUTE fromNode='C{k % 20}' fromField='fraction_changed' toNode='S{k}' toField='set_fraction'/>\n"
               f"<ROUTE fromNode='S{k}' fromField='value_changed' toNode='G{k}' toField='integerKey'/>\n")
    yield TAIL


def _grid_mesh(rng: random.Random, side: int, coloured: bool) -> Iterator[str]:
    """A side x side vertex grid displaced by seeded noise, as one IndexedFaceSet."""
    phase = [rng.uniform(0, 6.3) for _ in range(4)]
    yield "<IndexedFaceSet creaseAngle='0.5' solid='false' coordIndex='"
    for r in range(side - 1):
        row = []
        for c in range(side - 1):
            a = r * side + c
            row.append(f"{a} {a + 1} {a + side} -1 {a + 1} {a + side + 1} {a + side} -1")
        yield " ".join(row) + " "
    yield "'"
    if coloured:
        # Per-vertex indices into a 16-colour palette, banded by grid row and column.
        yield " colorPerVertex='true' colorIndex='"
        for r in range(side - 1):
            row = []
            for c in range(side - 1):
                p, q, u, v = (r + c) % 16, (r + c + 1) % 16, (r + 1 + c) % 16, (r + c + 2) % 16
                row.append(f"{p} {q} {u} -1 {q} {v} {u} -1")
            yield " ".join(row) + " "
        yield "'"
    # Integer grid coordinates; the enclosing Transform scales the mesh to 10 m.
    yield "><Coordinate point='"
    step = 10.0 / (side - 1)
    for r in range(side):
        row = []
        for c in range(side):
            y = (0.3 * math.sin(c * step * 1.7 + phase[0]) * math.cos(r * step * 1.3 + phase[1])
                 + 0.05 * rng.random()) / step
            row.append(f"{c} {f(y, 2)} {r}")
        yield ", ".join(row) + ", "
    yield "'/>"
    if coloured:
        yield "<Color color='" + ", ".join(
            f"{f(k / 15, 2)} {f(1 - k / 15, 2)} {f(0.5 + 0.5 * math.sin(phase[2] + k), 2)}" for k in range(16)) + "'/>"
    yield "</IndexedFaceSet>"


def cad(n: int = 300, seed: int = 300, min_tris: int = 20000, max_tris: int = 60000) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    yield "<Viewpoint position='100 60 260' orientation='1 0 0 -0.3'/>\n"
    for k in range(n):
        x, z = 12 * (k % 20), -12 * (k // 20)
        if k % 3 != 2:
            side = 1 + round(math.sqrt(rng.randint(min_tris, max_tris) / 2))
        scale = f(10.0 / (side - 1), 6)
        yield "<Group>" * 5 + f"<Group><Transform translation='{f(x)} 0 {f(z)}' scale='{scale} {scale} {scale}'><Shape>"
        yield f"<Appearance><Material diffuseColor='{colour(rng)}'/></Appearance>"
        if k % 3 == 2:
            yield f"<IndexedFaceSet USE='M{k - 1}'/>"
        else:
            yield f"<!-- {2 * (side - 1) ** 2} triangles -->"
            mesh = "".join(_grid_mesh(rng, side, coloured=k % 2 == 0))
            yield mesh.replace("<IndexedFaceSet ", f"<IndexedFaceSet DEF='M{k}' ", 1)
        yield "</Shape></Transform></Group>" + "</Group>" * 5 + "\n"
    yield TAIL


def inline_child(index: int, seed: int) -> Iterator[str]:
    rng = random.Random(seed * 1000 + index)
    yield HEAD
    for v in range(2 + index % 3):
        yield f"<Viewpoint description='child {index} view {v}' position='{f(4 * v)} 2 12'/>\n"
    yield "<Transform DEF='Spin'>\n"
    for s in range(rng.randint(50, 200)):
        yield (f"<Transform translation='{f(rng.uniform(-5, 5))} {f(rng.uniform(0, 3))} {f(rng.uniform(-5, 5))}'"
               f" scale='{f(0.2 + 0.5 * rng.random())} {f(0.2 + 0.5 * rng.random())} {f(0.2 + 0.5 * rng.random())}'>"
               f"<Shape><Appearance><Material diffuseColor='{colour(rng)}'/></Appearance>"
               f"{PRIMITIVES[s % 4]}</Shape></Transform>\n")
    yield "</Transform>\n"
    yield (f"<TimeSensor DEF='Clock' loop='true' cycleInterval='{f(3 + index * 0.1)}'/>\n"
           "<OrientationInterpolator DEF='Turn' key='0 0.25 0.5 0.75 1' keyValue='0 1 0 0, 0 1 0 1.5708, 0 1 0 3.1416, 0 1 0 4.7124, 0 1 0 6.2832'/>\n"
           "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Turn' toField='set_fraction'/>\n"
           "<ROUTE fromNode='Turn' fromField='value_changed' toNode='Spin' toField='set_rotation'/>\n")
    yield TAIL


def inline_root(n: int = 80, children: int = 20) -> Iterator[str]:
    yield HEAD
    yield "<Viewpoint position='60 40 140' orientation='1 0 0 -0.3'/>\n"
    for k in range(n):
        yield (f"<Transform translation='{f(15 * (k % 10))} 0 {f(-15 * (k // 10))}'>"
               f"<Inline url='\"inline80/child_{k % children:02d}.x3d\"'/></Transform>\n")
    yield TAIL


def deep6x5() -> Iterator[str]:
    def tree(depth: int) -> Iterator[str]:
        if depth == 0:
            yield "<Shape><Box/></Shape>"
            return
        # Alternate X and Y, shrinking the spacing after each pair of levels.
        spacing = 3 * 5 ** ((depth - 1) // 2)
        for offset in range(-2, 3):
            x, y = (0, offset * spacing) if depth % 2 else (offset * spacing, 0)
            yield f"<Transform translation='{x} {y} 0'>"
            yield from tree(depth - 1)
            yield "</Transform>\n"

    yield HEAD
    yield "<Viewpoint position='0 0 400'/>"
    yield from tree(6)
    yield TAIL


def shadows(n: int = 30, seed: int = 30) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    yield (f"<Viewpoint position='{f(1.5 * n)} 20 40' orientation='1 0 0 -0.35'/>\n"
           "<NavigationInfo headlight='false'/>\n"
           "<DirectionalLight direction='-0.5 -1 -0.4' ambientIntensity='0.3' shadows='true'/>\n"
           f"<Transform translation='{f(1.5 * n)} -0.05 {f(-1.5 * n)}'><Shape><Appearance><Material/></Appearance>"
           f"<Box size='{4 * n} 0.1 {4 * n}'/></Shape></Transform>\n")
    for k in range(n * n):
        h = 1 + 3 * rng.random()
        yield (f"<Transform translation='{3 * (k % n)} {f(h / 2)} {-3 * (k // n)}' scale='1 {f(h)} 1'>"
               f"<Shape><Appearance><Material diffuseColor='{colour(rng)}'/></Appearance>"
               f"{PRIMITIVES[k % 4]}</Shape></Transform>\n")
    yield TAIL


def lines(count: int = 300, points: int = 1000, seed: int = 12) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD
    yield "<Viewpoint position='0 0 60'/>\n<Shape><Appearance><Material emissiveColor='0.4 0.8 1'/></Appearance>"
    yield f"<LineSet vertexCount='{' '.join([str(points)] * count)}'><Coordinate point='"
    for _ in range(count):
        a, b, c = (rng.uniform(0, 6.3) for _ in range(3))
        r = rng.uniform(5, 20)
        for k in range(points):
            t = k * 0.02
            yield f"{f(r * math.cos(t + a), 2)} {f(r * math.sin(1.3 * t + b), 2)} {f(r * math.sin(0.7 * t + c), 2)} "
    yield "'/></LineSet></Shape>\n" + TAIL


def splats(n: int = 200_000, seed: int = 13) -> Iterator[str]:
    rng = random.Random(seed)
    yield HEAD.replace("version='4.0'", "version='4.1'")
    yield "<Viewpoint position='0 0 30'/>\n<Shape><GaussianSplats positions='"
    for _ in range(n):
        yield " ".join(f(rng.gauss(0, 4), 2) for _ in range(3)) + " "
    yield "' orientations='"
    for _ in range(n):
        yield f"0 0 1 {f(rng.uniform(0, 3.14), 2)} "
    yield "' scales='"
    for _ in range(n):
        yield " ".join(f(rng.uniform(0.02, 0.12), 3) for _ in range(3)) + " "
    yield "' opacities='"
    for _ in range(n):
        yield f(rng.uniform(0.2, 0.9), 2) + " "
    yield "' sphericalHarmonicsDegree0Coef0='"
    for _ in range(n):
        yield " ".join(f(rng.uniform(-1.5, 1.5), 2) for _ in range(3)) + " "
    yield "'/></Shape>\n" + TAIL


def write(path: Path, chunks: Iterator[str]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="\n") as out:
        for chunk in chunks:
            out.write(chunk)


def write_inline80(out: Path, seed: int = 80) -> None:
    for i in range(20):
        write(out / "inline80" / f"child_{i:02d}.x3d", inline_child(i, seed))
    write(out / "inline80.x3d", inline_root())


SCENES: dict[str, Callable[[Path], None]] = {
    "city100": lambda out: write(out / "city100.x3d", city()),
    "lodfield60": lambda out: write(out / "lodfield60.x3d", lodfield()),
    "b10": lambda out: write(out / "b10.x3d", b10()),
    "animated50": lambda out: write(out / "animated50.x3d", b10()),
    "tracks50": lambda out: write(out / "tracks50.x3d", tracks()),
    "cad300": lambda out: write(out / "cad300.x3d", cad()),
    "deep6x5": lambda out: write(out / "deep6x5.x3d", deep6x5()),
    "inline80": write_inline80,
    "shadows": lambda out: write(out / "shadows.x3d", shadows()),
    "lines": lambda out: write(out / "lines.x3d", lines()),
    "splats": lambda out: write(out / "splats.x3d", splats()),
}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=Path, help="output directory")
    parser.add_argument("scenes", nargs="*", help=f"scenes to write: {', '.join(SCENES)} (default: all)")
    args = parser.parse_args(argv)
    unknown = [name for name in args.scenes if name not in SCENES]
    if unknown:
        parser.error(f"unknown scene: {', '.join(unknown)}")
    for name in args.scenes or SCENES:
        SCENES[name](args.out)
        print(f"wrote {name}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
