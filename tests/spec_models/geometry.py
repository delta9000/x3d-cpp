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
from typing import Callable

from . import framework as fw
from . import x3dmath as xm
from .framework import READING, Rule, Want, encode

ATTRIBUTES = {"normal": "SFVec3f", "color": "SFColorRGBA", "texcoord": "SFVec2f",
              "tangent": "SFVec4f", "fog": "SFFloat",
              "attrib": "MFFloat"}      # every attribute node's values, in attrib order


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
    # Further rules the primitive's corner positions depend on.
    also: tuple[str, ...] = ()


@dataclass
class Check:
    """An item-level value: a flag, or with want None a stream that must be absent.

    A dotted name reads inside the item: `material.line.linetype`, or
    `textures.0.url` for a list entry. `pick` computes the value from the
    dumped item instead, and `name` then only labels it."""

    name: str
    ftype: str
    want: Want | None
    rule: str
    pick: Callable[[dict], object] | None = field(default=None, repr=False)

    def read(self, item: dict):
        if self.pick is not None:
            try:
                return self.pick(item)
            except (AttributeError, IndexError, KeyError, TypeError, ValueError):
                return None              # the output lacks the form the value has
        value = item
        for step in self.name.split("."):
            if isinstance(value, list):
                value = value[int(step)] if int(step) < len(value) else None
            elif isinstance(value, dict):
                value = value.get(step)
            else:
                return None
        return value


@dataclass
class MeshPrediction:
    topology: str = "TRIANGLES"
    primitives: list[Primitive] = field(default_factory=list)
    checks: list[Check] = field(default_factory=list)
    # The rule that says no primitive beyond the predicted ones is drawn.
    extra_rule: str = ""
    # The whole mesh is undefined: nothing is compared.
    open_rule: str = ""
    # The model is about the item's descriptors: only `checks` are compared.
    checks_only: bool = False
    # For a node whose tessellation the clause leaves to the browser: the parts
    # of its surface. Triangles are then checked against the parts, not matched.
    surface: list[SurfacePart] = field(default_factory=list)
    # For a curve drawn as line segments whose vertices the clause leaves to the
    # browser (an arc, a circle): segments are checked against the curve.
    curve: CurvePart | None = None


@dataclass
class SurfacePart:
    """A smooth part of a primitive's surface (a cylinder's side, a cap).

    Each observed triangle must have every corner on one part and face that
    part's outside; a part's triangles must cover it once, so their edges pair
    up except along the part's rim; each corner's values are predicted from
    its position. An edge along the rim joins two rim points with no part of
    the surface between them."""

    name: str
    rule: str
    on: Callable[[tuple], bool]
    rim: Callable[[tuple, tuple], bool]     # is the edge a-b along the part's rim?
    outward: Callable[[tuple], tuple]
    values: Callable[[tuple], dict]
    value_rules: tuple[str, ...] = ()
    triangle: Callable[[list[tuple]], bool] | None = None
    also: tuple[str, ...] = ()


@dataclass
class CurvePart:
    """A curve drawn as line segments.

    `param` gives a point's place along the curve, from 0 at its start to 1 at
    its end (in [0, 1) round a closed curve), or None off it. The segments must
    join the observed vertices in order of place, each neighbour to the next,
    with nothing skipped or doubled; an open curve's vertices must include both
    ends."""

    name: str
    rule: str
    param: Callable[[tuple], float | None]
    closed: bool
    values: Callable[[tuple], dict] = lambda q: {}
    value_rules: tuple[str, ...] = ()


class MeshModel:
    """Base of every geometry model."""

    node = ""
    rules: dict[str, Rule] = {}
    covers: tuple[str, ...] = ()
    # Fields of other nodes in the scene whose effect on the mesh the model decides.
    also_covers: dict[str, tuple[str, ...]] = {}
    # True for a further model of a node, about cases its first model leaves out.
    further = False
    # Observed positions within this distance of a predicted one are taken as
    # it: for nodes whose vertices the runtime computes (in float32) rather
    # than copies. 0 compares positions exactly.
    position_tol = 0.0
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

    def events(self, name: str) -> list[tuple[int, str]]:
        """Actions sent before the mesh is read, as (tick from 1 to 3, scenario action)."""
        return []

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
    tangents = _chunks(item.get("tangents"), 4)
    fog = item.get("fogDepths")
    attributes = [_chunks(a["values"], a["components"]) for a in item.get("attributes") or []]
    corners = []
    for i, p in enumerate(positions):
        corners.append({
            "position": p,
            "normal": normals[i] if normals and i < len(normals) else None,
            "color": colors[i] if colors and i < len(colors) else None,
            "texcoord": tex[i] if tex and i < len(tex) else None,
            "tangent": tangents[i] if tangents and i < len(tangents) else None,
            "fog": fog[i] if fog and i < len(fog) else None,
            "attrib": [x for a in attributes for x in (a[i] if i < len(a) else ())],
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
    readings = {r for r, spec in model.rules.items() if spec.kind == "reading"}

    def settled(rule: str, also: tuple[str, ...] = ()) -> None:
        hits[rule] += 1
        for extra in also:
            hits["also:" + extra] += 1
        if rule in readings or not readings.isdisjoint(also):
            hits[READING] += 1

    if p.open_rule:
        hits["open:" + p.open_rule] += 1
        return out, hits
    if item is None:
        must = [x for x in p.primitives if x.presence == fw.MUST]
        if must:
            settled(must[0].rule)
            out.append(GeoMismatch(must[0].rule, "mesh", f"{len(must)} primitives", "no mesh"))
        elif p.curve is not None or p.surface:
            rule = p.curve.rule if p.curve is not None else p.surface[0].rule
            settled(rule, p.surface[0].also if p.surface else ())
            out.append(GeoMismatch(rule, "mesh", "drawn", "no mesh"))
        elif p.checks_only:
            settled(p.checks[0].rule)
            out.append(GeoMismatch(p.checks[0].rule, "item", "drawn", "missing"))
        elif p.extra_rule:
            settled(p.extra_rule)
        return out, hits
    seen = observe_mesh(item)
    if model.position_tol and p.primitives:
        snap_positions(seen, p, model.position_tol)
    for c in p.checks:
        settled(c.rule)
        actual = c.read(seen.raw)
        if c.want is None:
            if actual is not None:
                out.append(GeoMismatch(c.rule, c.name, "absent", "present"))
        elif (actual is None or (isinstance(actual, list) and None in actual)
              or not c.want.accepts(c.ftype, actual)):
            out.append(GeoMismatch(c.rule, c.name, c.want.show(c.ftype), repr(actual)))
    if p.checks_only:
        return out, hits
    if p.surface:
        compare_surface(model, p, seen, out, hits, settled)
        return out, hits
    if p.curve is not None:
        compare_curve(model, p, seen, out, hits, settled)
        return out, hits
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
            home = polygon_home(polygons, [c["position"] for c in corners], flip)
            if home is not None:
                home[2].append(corners)
                continue
            if len({c["position"] for c in corners}) < 3 and p.topology == "TRIANGLES":
                hits["open:collapsed"] += 1        # covers nothing: drawn or not
                continue
            rule = p.extra_rule or (p.primitives[0].rule if p.primitives else "")
            settled(rule)
            out.append(GeoMismatch(rule, "primitive", "no such primitive",
                                   " | ".join(_show("SFVec3f", c["position"]) for c in corners)))
            continue
        prim = pending[key].pop(0)
        if prim.presence == fw.MUST:
            settled(prim.rule, prim.also)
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
            settled(prim.rule, prim.also)
            out.append(GeoMismatch(prim.rule, "primitive",
                                   " | ".join(_show("SFVec3f", c.position) for c in prim.corners),
                                   "missing (or facing the other way)"))
    if p.extra_rule and not out:
        settled(p.extra_rule)
    return out, hits


def merge_close(seen: ObservedMesh, tol: float) -> None:
    """Give observed positions within tol of each other one value (a seam's two
    copies of a vertex can differ in the last bits)."""
    cell = 4.0 * tol
    grid_: dict[tuple, list[tuple]] = collections.defaultdict(list)
    # Unindexed meshes repeat the same vertex for every incident triangle.
    # Representatives never move, so an exact repeat of one needs no search.
    representatives: dict[tuple, tuple] = {}
    for corner in seen.corners:
        q = corner["position"]
        if q in representatives:
            corner["position"] = representatives[q]
            continue
        home = tuple(int(x // cell) for x in q)
        found = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for cand in grid_.get((home[0] + dx, home[1] + dy, home[2] + dz), ()):
                        if found is None and xm.norm(xm.sub(cand, q)) <= tol:
                            found = cand
        if found is None:
            grid_[home].append(q)
            representatives[q] = q
        else:
            corner["position"] = found


def _triangle_measures(a, b, c):
    """Unnormalized face normal and squared length of the longest edge."""
    ab, ac, bc = xm.sub(b, a), xm.sub(c, a), xm.sub(c, b)
    return cross(ab, ac), max(xm.norm(ab), xm.norm(bc), xm.norm(ac)) ** 2


def compare_surface(model: MeshModel, p: MeshPrediction, seen: ObservedMesh,
                    out: list[GeoMismatch], hits: collections.Counter, settled) -> None:
    merge_close(seen, model.position_tol)
    if seen.topology != "TRIANGLES":
        settled(p.extra_rule)
        out.append(GeoMismatch(p.extra_rule, "topology", "TRIANGLES", seen.topology))
        return
    flip = not seen.ccw
    edges = {part.name: collections.Counter() for part in p.surface}
    used = {part.name: 0 for part in p.surface}
    # Adjacent triangles share the prediction at a position on a part, but
    # each emitted corner (including both sides of a seam) must still match.
    predictions: dict[tuple, dict] = {}
    for prim_idx in seen.primitives:
        corners = [seen.corners[i] for i in prim_idx]
        tri = [c["position"] for c in corners]
        if flip:
            tri = [tri[0], tri[2], tri[1]]
        rh, span = _triangle_measures(*tri)
        if len(set(tri)) < 3 or xm.norm(rh) <= 1e-6 * span:
            hits["open:collapsed"] += 1                 # covers nothing
            continue
        holders = [part for part in p.surface if all(part.on(q) for q in tri)
                   and (part.triangle is None or part.triangle(tri))]
        if not holders:
            settled(p.extra_rule)
            out.append(GeoMismatch(p.extra_rule, "triangle", "on the surface",
                                   " | ".join(_show("SFVec3f", q) for q in tri)))
            continue
        centre = tuple(sum(axis) / 3 for axis in zip(*tri))
        facing = [part for part in holders if xm.dot(rh, part.outward(centre)) > 0]
        part = (facing or holders)[0]
        settled(part.rule, part.also)
        used[part.name] += 1
        if not facing:
            out.append(GeoMismatch(part.rule, f"{part.name} triangle",
                                   "facing outward", "facing inward"))
        for a, b in zip(tri, tri[1:] + tri[:1]):
            edges[part.name][(a, b)] += 1
        for got in corners:
            q = got["position"]
            key = part.name, q
            first = key not in predictions
            if first:
                predictions[key] = part.values(q)
            for attr, spec in predictions[key].items():
                if spec is None:
                    if first:
                        hits["open:" + attr] += 1
                    continue
                want, rule, also = spec
                if first:
                    settled(rule, also)
                value = got[attr]
                if value is None or not want.accepts(ATTRIBUTES[attr], value):
                    out.append(GeoMismatch(rule, f"{attr} at {_show('SFVec3f', q)} ({part.name})",
                                           want.show(ATTRIBUTES[attr]),
                                           _show(ATTRIBUTES[attr], value)))
    if not any(m.rule == p.extra_rule for m in out):
        settled(p.extra_rule)
    for part in p.surface:
        if not used[part.name]:
            settled(part.rule, part.also)
            out.append(GeoMismatch(part.rule, part.name, "drawn", "missing"))
            continue
        e = edges[part.name]
        loose = []
        for (a, b), n in e.items():
            back = e.get((b, a), 0)
            if n > 1 or (n > back and not part.rim(a, b)):
                loose.append((a, b))
        if loose:
            a, b = loose[0]
            out.append(GeoMismatch(part.rule, f"{part.name} coverage",
                                   "covered once, edges paired except on the rim",
                                   f"{len(loose)} loose edges, e.g. {_show('SFVec3f', a)} -> "
                                   f"{_show('SFVec3f', b)}"))


def compare_curve(model: MeshModel, p: MeshPrediction, seen: ObservedMesh,
                  out: list[GeoMismatch], hits: collections.Counter, settled) -> None:
    curve = p.curve
    merge_close(seen, model.position_tol)
    settled(curve.rule)
    if seen.topology != "LINES":
        out.append(GeoMismatch(curve.rule, "topology", "LINES", seen.topology))
        return
    place: dict[tuple, float] = {}
    segments: set = set()
    counted: set = set()
    for prim_idx in seen.primitives:
        corners = [seen.corners[i] for i in prim_idx]
        a, b = (c["position"] for c in corners)
        if a == b:
            hits["open:collapsed"] += 1
            continue
        off = [q for q in (a, b) if curve.param(q) is None]
        if off:
            out.append(GeoMismatch(curve.rule, "segment", f"on the {curve.name}",
                                   f"{_show('SFVec3f', a)} -> {_show('SFVec3f', b)}"))
            continue
        key = tuple(sorted((a, b)))
        if key in segments:
            out.append(GeoMismatch(curve.rule, "segment", "drawn once",
                                   f"{_show('SFVec3f', a)} -> {_show('SFVec3f', b)} twice"))
        segments.add(key)
        for got in corners:
            q = got["position"]
            place[q] = curve.param(q)
            for attr, spec in curve.values(q).items():
                first = (q, attr) not in counted
                counted.add((q, attr))
                if spec is None:
                    if first:
                        hits["open:" + attr] += 1
                    continue
                want, rule, also = spec
                if first:
                    settled(rule, also)
                value = got[attr]
                if value is None or not want.accepts(ATTRIBUTES[attr], value):
                    out.append(GeoMismatch(rule, f"{attr} at {_show('SFVec3f', q)}",
                                           want.show(ATTRIBUTES[attr]),
                                           _show(ATTRIBUTES[attr], value)))
    if not place:
        out.append(GeoMismatch(curve.rule, curve.name, "drawn", "missing"))
        return
    order = sorted(place, key=lambda q: place[q])
    want = {tuple(sorted(pair)) for pair in zip(order, order[1:])}
    if curve.closed and len(order) > 2:
        want.add(tuple(sorted((order[-1], order[0]))))
    if not curve.closed:
        ends = (place[order[0]], place[order[-1]])
        if ends[0] > 1e-4 or ends[1] < 1 - 1e-4:
            out.append(GeoMismatch(curve.rule, f"{curve.name} ends", "from 0 to 1 along it",
                                   f"from {ends[0]:.6g} to {ends[1]:.6g}"))
    if want != segments:
        extra = sorted(segments - want)
        gap = sorted(want - segments)
        shown = extra[0] if extra else gap[0]
        out.append(GeoMismatch(curve.rule, f"{curve.name} coverage",
                               "segments joining neighbours along it",
                               f"{len(extra)} out of order, {len(gap)} gaps, e.g. "
                               f"{_show('SFVec3f', shown[0])} -> {_show('SFVec3f', shown[1])}"))


def snap_positions(seen: ObservedMesh, p: MeshPrediction, tol: float) -> None:
    """Replace each observed position by the predicted position within tol of it."""
    cell = 4.0 * tol
    grid_: dict[tuple, list[tuple]] = collections.defaultdict(list)
    for prim in p.primitives:
        for c in prim.corners:
            grid_[tuple(int(x // cell) for x in c.position)].append(c.position)
    for corner in seen.corners:
        q = corner["position"]
        home = tuple(int(x // cell) for x in q)
        best, best_d = None, tol
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for cand in grid_.get((home[0] + dx, home[1] + dy, home[2] + dz), ()):
                        d = xm.norm(xm.sub(cand, q))
                        if d <= best_d:
                            best, best_d = cand, d
        if best is not None:
            corner["position"] = best


def polygon_home(polygons: list[tuple], tri: list[tuple], flip: bool):
    """The predicted polygon an observed triangle belongs to: one holding all its
    corners, preferring one it faces the same way as (two caps can share corners)."""
    holders = [poly for poly in polygons if set(tri) <= poly[1]]
    if len(holders) > 1:
        oriented = [tri[0], tri[2], tri[1]] if flip else tri
        rh = face_normal(*oriented)
        facing = [poly for poly in holders
                  if xm.dot(rh, newell_normal([c.position for c in poly[0].corners])) > 0]
        holders = facing or holders
    return holders[0] if holders else None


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
            settled(prim.rule, prim.also)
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
        rh, span = _triangle_measures(*tri)
        if xm.norm(rh) > 1e-6 * span:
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
    boundary = collections.Counter((a, b) for a, b in zip(front, front[1:] + front[:1])
                                   if a != b)
    if prim.presence == fw.MUST:
        settled(prim.rule, prim.also)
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
        if (prim.rule == rule or rule in prim.also) and prim.presence == fw.MUST:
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
    for part in p.surface:
        if part.rule == rule or rule in part.also:
            part.on = lambda q: False             # every triangle leaves the surface
            changed += 1
        if rule in part.value_rules:
            def broken(q, values=part.values):
                got = values(q)
                for attr, spec in got.items():
                    if spec is not None and (spec[1] == rule or rule in spec[2]) and \
                            spec[0].values:
                        got[attr] = (fw._broken(ATTRIBUTES[attr], spec[0]), spec[1], spec[2])
                return got
            part.values = broken
            changed += 1
    if p.curve is not None and rule in (p.curve.rule, p.extra_rule):
        p.curve.param = lambda q: None           # every segment leaves the curve
        changed += 1
    if p.curve is not None and rule in p.curve.value_rules:
        def broken_curve(q, values=p.curve.values):
            got = values(q)
            for attr, spec in got.items():
                if spec is not None and (spec[1] == rule or rule in spec[2]) and spec[0].values:
                    got[attr] = (fw._broken(ATTRIBUTES[attr], spec[0]), spec[1], spec[2])
            return got
        p.curve.values = broken_curve
        changed += 1
    if p.curve is not None:
        return changed
    if p.surface and p.extra_rule == rule:
        p.surface = p.surface[:-1] if len(p.surface) > 1 else p.surface
        if len(p.surface) == 1:
            p.surface[0].on = lambda q: False
        changed += 1
        return changed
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


def scenario_text(cases: list[tuple[str, MeshModel]]) -> str:
    """One tick, or with events four ticks of them before the one the mesh is read at."""
    events = sorted(((tick, action) for name, model in cases
                     for tick, action in model.events(name)), key=lambda e: e[0])
    if not events:
        return SCENARIO
    return ("fps 8\nticks 5\n" + "".join(f"at {tick / 8} {action}\n" for tick, action in events)
            + "at 0.5 mesh\n")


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
    result = fw.run_runner(runner, scene_text(cases), scenario_text(cases), workdir,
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


def repro(model_cls: type[MeshModel], seed: int, batch: int, index: int) -> tuple[str, str]:
    """One case alone: its scene and its scenario."""
    case = [("N", build_cases(model_cls, seed, batch)[index])]
    return scene_text(case), scenario_text(case)


def selfcheck_seed(runner: str, model_cls: type[MeshModel], seed: int, batch: int,
                   workdir: Path) -> tuple[set[str], set[str]]:
    models = build_cases(model_cls, seed, batch)
    cases = [(f"N{i}", m) for i, m in enumerate(models)]
    result = fw.run_runner(runner, scene_text(cases), scenario_text(cases), workdir,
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
