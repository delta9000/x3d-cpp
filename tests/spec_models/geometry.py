"""Geometry spec models: predictions about the meshes a host receives.

A geometry model owns one geometry node. It draws a configuration, writes the
node in a Shape, and predicts the triangles, lines or points of the extracted
mesh with the normal, colour and texture coordinate at every corner. The
runner dumps each placement's streams (`at T mesh` in x3d_scene_run); the
comparison matches observed primitives to predicted ones by their positions,
because the order of primitives and the sharing of vertices in the mesh are
the host interface's choice, not the clause's.

Each compared value names the rule that decided it, as in framework.py. A
value the clause leaves open is predicted as None and counted apart.
"""

from __future__ import annotations

import collections
import random
from dataclasses import dataclass, field
from pathlib import Path

from . import framework as fw
from . import x3dmath as xm
from .framework import READING, Rule, Want, encode

ATTRIBUTES = {"normal": "SFVec3f", "color": "SFColorRGBA", "texcoord": "SFVec2f"}


@dataclass
class Corner:
    """A predicted corner: its exact position and, per attribute, the values
    allowed and the deciding rule, or None when the clause leaves it open."""

    position: tuple
    values: dict[str, tuple[Want, str, tuple[str, ...]] | None] = field(default_factory=dict)


@dataclass
class Primitive:
    """A predicted triangle, line segment or point.

    `corners` are in front-facing order for a triangle: counter-clockwise seen
    from the side the geometry's normals point to. presence MAY marks a
    primitive the clause lets a browser drop (a degenerate triangle)."""

    corners: list[Corner]
    rule: str
    presence: str = fw.MUST


@dataclass
class Check:
    """A mesh-level value: a flag, or with want None a stream that must be absent."""

    name: str
    ftype: str
    want: Want | None
    rule: str


@dataclass
class MeshPrediction:
    topology: str = "TRIANGLES"
    primitives: list[Primitive] = field(default_factory=list)
    checks: list[Check] = field(default_factory=list)
    # The rule that says no primitive beyond the predicted ones is drawn.
    extra_rule: str = ""
    # The whole mesh is undefined: nothing is compared.
    open_rule: str = ""


class MeshModel:
    """Base of every geometry model."""

    node = ""
    rules: dict[str, Rule] = {}
    covers: tuple[str, ...] = ()
    texture = True      # put an ImageTexture in the Appearance, so texture coordinates matter

    def __init__(self, rng: random.Random):
        self.configure(rng)

    def configure(self, rng: random.Random) -> None:
        raise NotImplementedError

    def geometry_xml(self) -> str:
        raise NotImplementedError

    def appearance_xml(self) -> str:
        tex = '<ImageTexture url="&quot;unresolved.png&quot;"/>' if self.texture else ""
        return f"<Appearance><Material/>{tex}</Appearance>"

    def xml(self, name: str) -> str:
        return f'<Shape DEF="{name}">{self.appearance_xml()}{self.geometry_xml()}</Shape>'

    def predict(self) -> MeshPrediction:
        raise NotImplementedError


# ------------------------------------------------------------- observation


@dataclass
class ObservedMesh:
    topology: str
    ccw: bool
    solid: bool
    corners: list[dict]          # per emitted vertex: position, normal, color, texcoord
    primitives: list[tuple[int, ...]]
    raw: dict


def _chunks(values, width):
    if values is None:
        return None
    return [tuple(values[i:i + width]) for i in range(0, len(values), width)]


def observe_mesh(item: dict) -> ObservedMesh:
    positions = _chunks(item["positions"], 3)
    normals = _chunks(item.get("normals"), 3)
    colors = _chunks(item.get("colors"), 4)
    sets = item.get("texcoordSets") or []
    tex = _chunks(sets[0] if sets else item.get("texcoords") or [], 2)
    corners = []
    for i, p in enumerate(positions):
        corners.append({
            "position": p,
            "normal": normals[i] if normals and i < len(normals) else None,
            "color": colors[i] if colors and i < len(colors) else None,
            "texcoord": tex[i] if tex and i < len(tex) else None,
        })
    width = {"TRIANGLES": 3, "LINES": 2, "POINTS": 1}[item["topology"]]
    idx = [int(i) for i in item["indices"]]
    prims = [tuple(idx[i:i + width]) for i in range(0, len(idx) - width + 1, width)]
    return ObservedMesh(item["topology"], item["ccw"], item["solid"], corners, prims, item)


# --------------------------------------------------------------- matching


def orientation_key(positions: list[tuple], front_flip: bool) -> tuple:
    """Positions sorted, and whether the given order is an even permutation of
    the sorted one (xor front_flip). Two oriented triangles with one key are
    the same triangle facing the same way."""
    order = sorted(range(len(positions)), key=lambda i: positions[i])
    parity = False
    perm = list(order)
    for i in range(len(perm)):           # parity by counting transpositions
        while perm[i] != i:
            j = perm[i]
            perm[i], perm[j] = perm[j], perm[i]
            parity = not parity
    if len(set(positions)) < 3:          # a segment, a point or a collapsed triangle
        return (tuple(positions[i] for i in order), False)   # has no facing
    return (tuple(positions[i] for i in order), parity != front_flip)


@dataclass
class GeoMismatch:
    rule: str
    what: str
    expected: str
    actual: str

    def line(self) -> str:
        return f"{self.what}: expected {self.expected}, got {self.actual}  [{self.rule}]"


def _show(ftype: str, value) -> str:
    return "none" if value is None else encode(ftype, value)


def compare_mesh(model: MeshModel, p: MeshPrediction, item: dict | None
                 ) -> tuple[list[GeoMismatch], collections.Counter]:
    out: list[GeoMismatch] = []
    hits: collections.Counter = collections.Counter()

    def settled(rule: str, also: tuple[str, ...] = ()) -> None:
        hits[rule] += 1
        for extra in also:
            hits["also:" + extra] += 1
        if any(r in model.rules and model.rules[r].kind == "reading" for r in (rule, *also)):
            hits[READING] += 1

    if p.open_rule:
        hits["open:" + p.open_rule] += 1
        return out, hits
    if item is None:
        must = [x for x in p.primitives if x.presence == fw.MUST]
        if must:
            settled(must[0].rule)
            out.append(GeoMismatch(must[0].rule, "mesh", f"{len(must)} primitives", "no mesh"))
        elif p.extra_rule:
            settled(p.extra_rule)
        return out, hits
    seen = observe_mesh(item)
    for c in p.checks:
        settled(c.rule)
        actual = seen.raw.get(c.name)
        if c.want is None:
            if actual is not None:
                out.append(GeoMismatch(c.rule, c.name, "absent", "present"))
        elif actual is None or not c.want.accepts(c.ftype, actual):
            out.append(GeoMismatch(c.rule, c.name, c.want.show(c.ftype), repr(actual)))
    if seen.topology != p.topology and (p.primitives or seen.primitives):
        rule = p.primitives[0].rule if p.primitives else p.extra_rule
        settled(rule)
        out.append(GeoMismatch(rule, "topology", p.topology, seen.topology))
        return out, hits
    flip = not seen.ccw
    pending: dict[tuple, list[Primitive]] = collections.defaultdict(list)
    polygons: list[tuple[Primitive, set, list]] = []
    for prim in p.primitives:
        if p.topology == "TRIANGLES" and len(prim.corners) > 3:
            polygons.append((prim, {c.position for c in prim.corners}, []))
        else:
            pending[orientation_key([c.position for c in prim.corners], False)].append(prim)
    for prim_idx in seen.primitives:
        corners = [seen.corners[i] for i in prim_idx]
        key = orientation_key([c["position"] for c in corners], flip)
        if not pending.get(key):
            home = next((poly for poly in polygons
                         if {c["position"] for c in corners} <= poly[1]), None)
            if home is not None:
                home[2].append(corners)
                continue
            rule = p.extra_rule or (p.primitives[0].rule if p.primitives else "")
            settled(rule)
            out.append(GeoMismatch(rule, "primitive", "no such primitive",
                                   " | ".join(_show("SFVec3f", c["position"]) for c in corners)))
            continue
        prim = pending[key].pop(0)
        if prim.presence == fw.MUST:
            settled(prim.rule)
        else:
            hits["open:" + prim.rule] += 1
        by_position = {c["position"]: c for c in corners}
        for corner in prim.corners:
            got = by_position[corner.position]
            for attr, spec in corner.values.items():
                if spec is None:
                    hits["open:" + attr] += 1
                    continue
                want, rule, also = spec
                settled(rule, also)
                value = got[attr]
                if value is None or not want.accepts(ATTRIBUTES[attr], value):
                    out.append(GeoMismatch(rule, f"{attr} at {_show('SFVec3f', corner.position)}",
                                           want.show(ATTRIBUTES[attr]),
                                           _show(ATTRIBUTES[attr], value)))
    for prim, _, parts in polygons:
        compare_polygon(prim, parts, flip, out, hits, settled)
    for left in pending.values():
        for prim in left:
            if prim.presence != fw.MUST:
                hits["open:" + prim.rule] += 1
                continue
            settled(prim.rule)
            out.append(GeoMismatch(prim.rule, "primitive",
                                   " | ".join(_show("SFVec3f", c.position) for c in prim.corners),
                                   "missing (or facing the other way)"))
    if p.extra_rule and not out:
        settled(p.extra_rule)
    return out, hits


def newell_normal(points: list[tuple]) -> tuple:
    """The right-hand-rule normal of a planar polygon, unnormalized (twice the area)."""
    n = [0.0, 0.0, 0.0]
    for a, b in zip(points, points[1:] + points[:1]):
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    return tuple(n)


def compare_polygon(prim: Primitive, parts: list[list[dict]], flip: bool,
                    out: list[GeoMismatch], hits: collections.Counter, settled) -> None:
    """A polygon is drawn as triangles on its own corners. They are a triangulation
    when every one faces the polygon's front and their directed edges, after the
    interior edges cancel in pairs, are the polygon's boundary once each: the
    winding number is then 1 inside and 0 outside, and since every triangle
    counts +1 where it lies, each point is covered once."""
    front = [c.position for c in prim.corners]
    name = " | ".join(_show("SFVec3f", q) for q in front)
    if not parts:
        if prim.presence == fw.MUST:
            settled(prim.rule)
            out.append(GeoMismatch(prim.rule, "polygon", name, "missing"))
        else:
            hits["open:" + prim.rule] += 1
        return
    normal = newell_normal(front)
    edges: collections.Counter = collections.Counter()
    facing_ok = True
    drawn = []                       # triangles with area; a sliver on three collinear
    for corners in parts:            # corners covers nothing, so its values are unseen
        tri = [c["position"] for c in corners]
        if flip:
            tri = [tri[0], tri[2], tri[1]]
        rh = face_normal(*tri)
        if xm.norm(rh) > 1e-9 * max(1.0, xm.norm(normal)):
            drawn.append(corners)
            if xm.dot(rh, normal) <= 0:
                facing_ok = False
        for a, b in zip(tri, tri[1:] + tri[:1]):
            if a != b:                       # a collapsed edge bounds nothing
                edges[(a, b)] += 1
    for (a, b) in list(edges):
        both = min(edges[(a, b)], edges[(b, a)])
        if both:
            edges[(a, b)] -= both
            edges[(b, a)] -= both
    boundary = collections.Counter(zip(front, front[1:] + front[:1]))
    if prim.presence == fw.MUST:
        settled(prim.rule)
        if not facing_ok or +edges != boundary:
            what = "a triangle faces away" if not facing_ok else "triangles do not tile it"
            out.append(GeoMismatch(prim.rule, "polygon", f"{name} triangulated on its corners",
                                   what))
    else:
        hits["open:" + prim.rule] += 1
    seen_corner: set[tuple] = set()
    specs = {c.position: c for c in prim.corners}
    for corners in drawn:
        for got in corners:
            corner = specs[got["position"]]
            for attr, spec in corner.values.items():
                first = (corner.position, attr) not in seen_corner
                seen_corner.add((corner.position, attr))
                if spec is None:
                    if first:
                        hits["open:" + attr] += 1
                    continue
                want, rule, also = spec
                if first:
                    settled(rule, also)
                value = got[attr]
                if value is None or not want.accepts(ATTRIBUTES[attr], value):
                    out.append(GeoMismatch(rule, f"{attr} at {_show('SFVec3f', corner.position)}",
                                           want.show(ATTRIBUTES[attr]),
                                           _show(ATTRIBUTES[attr], value)))


# --------------------------------------------------------------- self-check


def break_mesh_rule(model: MeshModel, p: MeshPrediction, rule: str) -> int:
    """Falsify what `rule` predicts, in place. Returns how many predictions changed."""
    changed = 0
    for c in p.checks:
        if c.rule == rule and c.want is None:
            c.want = fw.ANY                      # demand the absent stream
            changed += 1
        elif c.rule == rule and c.want.values:
            broken = fw._broken(c.ftype, c.want)
            if broken.values:
                c.want = broken
                changed += 1
    for prim in p.primitives:
        if prim.rule == rule and prim.presence == fw.MUST:
            # Move one corner: the observed primitive no longer matches.
            first = prim.corners[0]
            prim.corners[0] = Corner(tuple(x + 0.5 for x in first.position), first.values)
            changed += 1
        for corner in prim.corners:
            for attr, spec in list(corner.values.items()):
                if spec is None:
                    continue
                want, r, also = spec
                if (r == rule or rule in also) and want.values:
                    broken = fw._broken(ATTRIBUTES[attr], want)
                    if broken.values:
                        corner.values[attr] = (broken, r, also)
                        changed += 1
    if p.extra_rule == rule:
        # Demand one primitive nobody draws.
        p.primitives.append(Primitive([Corner((1e6, 0.0, 0.0)), Corner((1e6, 1.0, 0.0)),
                                       Corner((1e6, 0.0, 1.0))][:{"TRIANGLES": 3, "LINES": 2,
                                                                  "POINTS": 1}[p.topology]],
                                      rule))
        changed += 1
    return changed


# ----------------------------------------------------------------- running


def scene_text(cases: list[tuple[str, MeshModel]]) -> str:
    body = "\n".join("    " + model.xml(name) for name, model in cases)
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<X3D profile="Full" version="4.0">\n  <Scene>\n'
            f"{body}\n  </Scene>\n</X3D>\n")


SCENARIO = "fps 8\nticks 1\nat 0 mesh\n"


def build_cases(model_cls: type[MeshModel], seed: int, batch: int) -> list[MeshModel]:
    return [model_cls(random.Random(f"{model_cls.__name__}:{seed}:{i}")) for i in range(batch)]


def items_of(result: dict) -> dict:
    meshes = result.get("meshes") or []
    return meshes[0]["items"] if meshes else {}


@dataclass
class GeoCase:
    model: str
    seed: int
    index: int
    mismatches: list[GeoMismatch]


def run_seed(runner: str, model_cls: type[MeshModel], seed: int, batch: int, workdir: Path
             ) -> tuple[list[GeoCase], collections.Counter]:
    models = build_cases(model_cls, seed, batch)
    cases = [(f"N{i}", m) for i, m in enumerate(models)]
    result = fw.run_runner(runner, scene_text(cases), SCENARIO, workdir,
                           f"{model_cls.__name__}-{seed}")
    items = items_of(result)
    failures: list[GeoCase] = []
    hits: collections.Counter = collections.Counter()
    for i, (name, model) in enumerate(cases):
        mismatches, case_hits = compare_mesh(model, model.predict(), items.get(name))
        hits.update(case_hits)
        if mismatches:
            failures.append(GeoCase(model_cls.__name__, seed, i, mismatches))
    return failures, hits


def repro(model_cls: type[MeshModel], seed: int, batch: int, index: int) -> str:
    model = build_cases(model_cls, seed, batch)[index]
    return scene_text([("N", model)])


def selfcheck_seed(runner: str, model_cls: type[MeshModel], seed: int, batch: int,
                   workdir: Path) -> tuple[set[str], set[str]]:
    models = build_cases(model_cls, seed, batch)
    cases = [(f"N{i}", m) for i, m in enumerate(models)]
    result = fw.run_runner(runner, scene_text(cases), SCENARIO, workdir,
                           f"{model_cls.__name__}-self-{seed}")
    items = items_of(result)
    caught: set[str] = set()
    tried: set[str] = set()
    for rule in model_cls.rules:
        for name, model in cases:
            prediction = model.predict()
            if not break_mesh_rule(model, prediction, rule):
                continue
            tried.add(rule)
            mismatches, _ = compare_mesh(model, prediction, items.get(name))
            if mismatches:
                caught.add(rule)
                break
    return caught, tried - caught


# ------------------------------------------------------------ shared helpers


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def face_normal(a, b, c):
    """The right-hand-rule normal of a, b, c, unnormalized (twice the area)."""
    return cross(xm.sub(b, a), xm.sub(c, a))


def angle_at(a, b, c) -> float:
    """The interior angle at a of triangle a, b, c."""
    import math
    u, v = xm.sub(b, a), xm.sub(c, a)
    nu, nv = xm.norm(u), xm.norm(v)
    if nu == 0 or nv == 0:
        return 0.0
    return math.acos(max(-1.0, min(1.0, xm.dot(u, v) / (nu * nv))))


UNIT_VECTORS = [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (0.6, 0.8, 0.0),
                (0.0, 0.6, 0.8), (0.8, 0.0, 0.6), (0.48, 0.6, 0.64), (0.36, 0.48, 0.8)]


def random_unit(rng: random.Random) -> tuple:
    v = list(rng.choice(UNIT_VECTORS))
    rng.shuffle(v)
    return tuple(x if rng.random() < 0.5 else -x for x in v)


def grid(rng: random.Random, lo: int, hi: int, step: int) -> float:
    return rng.randint(lo, hi) / step
