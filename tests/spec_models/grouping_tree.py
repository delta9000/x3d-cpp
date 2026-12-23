"""A tree of grouping nodes under edits (clause 10, 9.4.1, 9.4.2, 23.4.1 to 23.4.3).

Every grouping node type holds boxes and other grouping nodes. Events add,
remove and replace children, set the Transform fields, hide groups, choose
children and turn bounding boxes on. The model predicts which boxes are drawn,
the world matrix of each, and the bounding boxes the host is asked to show.

Every node is defined in a Switch that chooses nothing, so a node taken out of
the tree keeps its DEF and can be put back.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import FrameCheck, Model, Prediction, Rule, Send, act, encode
from .grouping import cross

IDENTITY = (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0)
VIEWER = (0.0, 0.0, 10.0)       # 23.3.1: the default viewpoint
FAR = 1.0e6                     # an LOD range no viewer here is beyond
KINDS = {"T": "Transform", "U": "Transform", "G": "Group", "W": "Switch", "B": "Billboard",
         "C": "Collision", "L": "LOD", "A": "Anchor", "K": "PickableGroup",
         "S": "StaticGroup", "I": "Inline"}
FIXED = ("S", "I")              # their content takes no events
SHAPES = tuple(f"X{i}" for i in range(6))


# Row-major 4x4 matrices acting on column vectors.
def mul(a, b) -> tuple:
    return tuple(sum(a[4 * r + k] * b[4 * k + c] for k in range(4))
                 for r in range(4) for c in range(4))


def move(v) -> tuple:
    return (1.0, 0.0, 0.0, v[0], 0.0, 1.0, 0.0, v[1], 0.0, 0.0, 1.0, v[2], 0.0, 0.0, 0.0, 1.0)


def turn(rotation) -> tuple:
    m = xm.rotation_matrix(rotation)
    return (*m[0:3], 0.0, *m[3:6], 0.0, *m[6:9], 0.0, 0.0, 0.0, 0.0, 1.0)


def stretch(s) -> tuple:
    return (s[0], 0.0, 0.0, 0.0, 0.0, s[1], 0.0, 0.0, 0.0, 0.0, s[2], 0.0, 0.0, 0.0, 0.0, 1.0)


def point(m, p) -> tuple:
    return tuple(m[4 * r] * p[0] + m[4 * r + 1] * p[1] + m[4 * r + 2] * p[2] + m[4 * r + 3]
                 for r in range(3))


def solve(m, p) -> tuple:
    """The point m takes to p, by Cramer's rule."""
    a, b, c = ((m[i], m[4 + i], m[8 + i]) for i in range(3))
    d = xm.sub(p, (m[3], m[7], m[11]))
    det = xm.dot(a, cross(b, c))
    return (xm.dot(d, cross(b, c)) / det, xm.dot(a, cross(d, c)) / det,
            xm.dot(a, cross(b, d)) / det)


def transform_matrix(f: dict) -> tuple:
    """10.4.4: P' = T C R SR S -SR -C P."""
    sr, back = f["scaleOrientation"], (*f["scaleOrientation"][:3], -f["scaleOrientation"][3])
    out = IDENTITY
    for step in (move(f["translation"]), move(f["center"]), turn(f["rotation"]), turn(sr),
                 stretch(f["scale"]), turn(back), move(xm.scale(f["center"], -1.0))):
        out = mul(out, step)
    return out


def corners(center, size) -> list[tuple]:
    return [tuple(c + s * d / 2 for c, s, d in zip(center, (i, j, k), size))
            for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)]


def bounds(points) -> tuple:
    return tuple(min(p[i] for p in points) for i in range(3)), \
        tuple(max(p[i] for p in points) for i in range(3))


def near(a, b, size: float) -> bool:
    return a is not None and len(a) == len(b) and \
        all(abs(x - y) <= 2e-5 * max(1.0, size) for x, y in zip(a, b))


TYPES = {"translation": "SFVec3f", "center": "SFVec3f", "scale": "SFVec3f",
         "rotation": "SFRotation", "scaleOrientation": "SFRotation", "visible": "SFBool",
         "bboxDisplay": "SFBool", "bboxCenter": "SFVec3f", "bboxSize": "SFVec3f",
         "whichChoice": "SFInt32", "axisOfRotation": "SFVec3f"}
DEFAULTS = {"visible": True, "bboxDisplay": False, "bboxCenter": (0.0, 0.0, 0.0),
            "bboxSize": (-1.0, -1.0, -1.0)}
TRANSFORM = {"translation": (0.0, 0.0, 0.0), "center": (0.0, 0.0, 0.0),
             "scale": (1.0, 1.0, 1.0), "rotation": (0.0, 0.0, 1.0, 0.0),
             "scaleOrientation": (0.0, 0.0, 1.0, 0.0)}


class State:
    """The tree at one tick."""

    def __init__(self, fields: dict, kids: dict):
        self.fields = {n: dict(f) for n, f in fields.items()}
        self.kids = {n: list(k) for n, k in kids.items()}
        self.last = {}          # node -> the rule of the edit that placed or took it


class GroupingTree(Model):
    node = root = "Group"
    parts = KINDS
    covers = (*(f"{n}.{f}" for n in "TGWBCLAK" for f in ("addChildren", "removeChildren", "children")),
              *(f"{n}.{f}" for n in KINDS if n != "U"
                for f in ("visible", "bboxDisplay", "bboxCenter", "bboxSize")),
              *(f"T.{f}" for f in TRANSFORM), "S.children", "W.whichChoice", "B.axisOfRotation",
              "C.proxy")
    rules = {
        "transform": Rule("10.4.4", "A Transform's children are scaled about center along the "
                          "axes scaleOrientation gives, then rotated about center, then "
                          "translated: T C R SR S -SR -C."),
        "no-transform": Rule("10.2.1", "Group, StaticGroup, Switch, LOD, Collision, Anchor, "
                             "PickableGroup and Inline add no transformation of their own."),
        "billboard": Rule("23.4.1", "A Billboard turns its children about axisOfRotation until "
                          "their Z axis lies in the plane of the axis and the viewer, on the "
                          "viewer's side."),
        "drawn": Rule("10.2.1", "A child of a grouping node in the scene is drawn."),
        "add": Rule("10.2.1", "addChildren appends the nodes that are not yet in children."),
        "remove": Rule("10.2.1", "removeChildren takes the listed nodes out of children."),
        "replace": Rule("4.4.2.2", "A value sent to children replaces the list: a node in it is "
                        "drawn, and one left out is not."),
        "once": Rule("10.2.1", "A node in addChildren that is already in children is ignored, so "
                     "it is drawn once."),
        "hidden": Rule("10.3.1", "With visible FALSE nothing in the group is drawn, whatever "
                       "visible is on the groups inside it."),
        "zero-scale": Rule("10.4.4", "A Transform with a zero scale component displays none of "
                           "its children."),
        "chosen": Rule("10.4.3", "A Switch draws the child at index whichChoice of its present "
                       "children, counted from 0."),
        "unchosen": Rule("10.4.3", "Every other child is not drawn, nor is any child when "
                         "whichChoice is negative or past the last one."),
        "level": Rule("23.4.3", "With the viewer nearer than the first range, an LOD draws the "
                      "first of its present children only."),
        "proxy": Rule("23.4.2", "A Collision's proxy is not drawn."),
        "box-off": Rule("10.3.1", "With bboxDisplay FALSE no bounding box is shown."),
        "box": Rule("10.2.2", "The box shown is bboxSize large round bboxCenter in the "
                    "coordinate system of the node's children."),
        "box-computed": Rule("10.3.1", "With the default bboxSize the box shown encloses what "
                             "the group draws."),
        "box-hidden": Rule("10.3.1", "A group's own visible FALSE does not hide its bounding "
                           "box."),
        "box-empty": Rule("10.3.1", "Whether a group without drawable content shows a box, or one "
                          "inside a hidden or zero-scaled group, is not stated.", "open"),
    }
    ticks = 14
    feed_ticks = tuple(range(14))
    clocks = [(8, 0.0), (16, 3.0)]

    # ------------------------------------------------------------ configure

    def value(self, rng: random.Random, field: str):
        def vec(lo, hi):
            return tuple(rng.randint(lo * 4, hi * 4) / 4 for _ in range(3))

        if field in ("translation", "center"):
            return vec(-4, 4)
        if field == "scale":
            return tuple(rng.choice((-1.5, 0.5, 0.75, 1.0, 1.0, 1.25, 2.0, 2.0) +
                                    ((0.0,) if rng.random() < 0.15 else ())) for _ in range(3))
        if field in ("rotation", "scaleOrientation"):
            axis = rng.choice(((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (0.6, 0.0, 0.8),
                               (0.0, -0.6, 0.8)))
            return (*axis, rng.randint(-24, 24) / 8)
        if field == "whichChoice":
            return rng.randint(-1, 4)
        if field == "bboxCenter":
            return vec(-2, 2)
        if field == "bboxSize":
            return rng.choice(((-1.0, -1.0, -1.0), tuple(rng.randint(0, 24) / 4 for _ in range(3))))
        if field == "axisOfRotation":
            return rng.choice(((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (0.6, 0.8, 0.0)))
        return rng.random() < 0.6

    @staticmethod
    def editable(n: str) -> list[str]:
        out = ["visible", "bboxDisplay"]
        if KINDS[n] == "Transform":
            out += [*TRANSFORM, *TRANSFORM]
        return out + {"W": ["whichChoice"] * 4, "B": ["axisOfRotation"] * 2}.get(n, [])

    def configure(self, rng: random.Random) -> None:
        self.sizes = {x: tuple(rng.randint(1, 8) / 4 for _ in range(3)) for x in SHAPES}
        self.sizes["IX"] = (0.5, 1.0, 1.5)
        groups = [n for n in KINDS if n not in FIXED]
        rng.shuffle(groups)
        self.order = groups             # a group holds only later groups: no cycles
        fields = {}
        for n in KINDS:
            f = dict(DEFAULTS)
            f["visible"] = rng.random() < 0.85
            f["bboxDisplay"] = rng.random() < 0.4
            if rng.random() < 0.5:
                f["bboxCenter"], f["bboxSize"] = (self.value(rng, "bboxCenter"),
                                                  self.value(rng, "bboxSize"))
            if KINDS[n] == "Transform":
                f |= {k: self.value(rng, k) if rng.random() < 0.6 else v
                      for k, v in TRANSFORM.items()}
            if n == "W":
                f["whichChoice"] = rng.randint(-1, 2)
            if n == "B":
                f["axisOfRotation"] = self.value(rng, "axisOfRotation")
            fields[n] = f
        self.inner = {"translation": self.value(rng, "translation")}     # inside the StaticGroup
        kids = {n: [] for n in groups} | {"S": ["X4", "X5"], "I": ["IX"]}
        self.loose = ("X0", "X1", "X2", "X3", "S", "I")
        for n in (*groups[1:], *self.loose):
            above = groups[:groups.index(n)] if n in groups else groups
            if rng.random() < 0.85:
                kids[rng.choice(above)].append(n)
        self.start = State(fields, kids)
        now = State(fields, kids)
        for k in range(1, self.clock.ticks):
            if rng.random() < 0.6:
                self.edit_children(rng, k, now)
            for _ in range(rng.choice((0, 1, 1, 2))):
                n = rng.choice(list(KINDS))
                f = rng.choice(self.editable(n))
                if not any(s.tick == k and s.field == f"{n}.{f}" for s in self.sends):
                    self.sends.append(Send(k, f"{n}.{f}", TYPES[f], self.value(rng, f)))

    def edit_children(self, rng: random.Random, k: int, now: State) -> None:
        n = rng.choice(self.order)
        held = {c for m, kids in now.kids.items() if m != n for c in kids}
        fit = [c for c in (*self.order[self.order.index(n) + 1:], *self.loose) if c not in held]
        verb = rng.choice(("addChildren", "addChildren", "removeChildren", "children"))
        if verb == "removeChildren":
            pool = [*now.kids[n], *now.kids[n], rng.choice(self.loose)]
        else:
            pool = fit
        chosen = list(dict.fromkeys(rng.choice(pool) for _ in range(rng.randint(1, 3)))) \
            if pool else []
        if not chosen:
            return
        text = " ".join(f"{{name}}_{c}" for c in chosen)
        self.sends.append(act(k, f"send {{name}}_{n}.{verb} {text}"))
        self.apply(now, self.sends[-1])

    # -------------------------------------------------------------- the scene

    def files(self, name: str) -> dict[str, str]:
        return {f"{name}-in.x3d": '<X3D profile="Full" version="4.0"><Scene>'
                f'{self.box(name, "IX")}</Scene></X3D>\n'}

    def box(self, name: str, x: str) -> str:
        return (f'<Shape DEF="{name}_{x}"><Box size="{encode("SFVec3f", self.sizes[x])}"/>'
                '</Shape>')

    def xml(self, name: str) -> str:
        def attrs(n):
            shown = {k: v for k, v in self.start.fields[n].items()
                     if v != DEFAULTS.get(k, TRANSFORM.get(k))}
            return "".join(f' {k}="{encode(TYPES[k], v)}"' for k, v in shown.items())

        parts = [self.box(name, x) for x in SHAPES[:4]]
        inner = encode("SFVec3f", self.inner["translation"])
        parts.append(f'<StaticGroup DEF="{name}_S"{attrs("S")}>{self.box(name, "X4")}'
                     f'<Transform translation="{inner}">{self.box(name, "X5")}</Transform>'
                     '</StaticGroup>')
        parts.append(f'<Inline DEF="{name}_I" url=\'"{name}-in.x3d"\'{attrs("I")}/>')
        for n in reversed(self.order):
            extra = f' range="{FAR:g}"' if n == "L" else ""
            kids = "".join(f'<{KINDS.get(c, "Shape")} USE="{name}_{c}"/>'
                           for c in self.start.kids[n])
            if n == "C":
                kids += (f'<Shape DEF="{name}_P" containerField="proxy"><Sphere radius="0.5"/>'
                         '</Shape>')
            parts.append(f'<{KINDS[n]} DEF="{name}_{n}"{attrs(n)}{extra}>{kids}</{KINDS[n]}>')
        top = self.order[0]
        return (f'<Group DEF="{name}"><Switch whichChoice="-1">{"".join(parts)}</Switch>'
                f'<{KINDS[top]} USE="{name}_{top}"/></Group>')

    # ------------------------------------------------------------- the clause

    @staticmethod
    def apply(state: State, s: Send) -> None:
        if s.field != "send":
            n, f = s.field.split(".")
            state.fields[n][f] = s.value
            return
        _, target, *names = s.value.replace("{name}_", "").split()
        n, verb = target.split(".")
        kids = state.kids[n]
        if verb == "addChildren":
            for c in names:
                state.last[c] = "once" if c in kids else "add"
                if c not in kids:
                    kids.append(c)
        elif verb == "removeChildren":
            state.last.update((c, "remove") for c in names if c in kids)
            kids[:] = [c for c in kids if c not in names]
        else:
            state.last.update((c, "replace") for c in {*kids, *names})
            kids[:] = names

    def matrix(self, state: State, n: str, above: tuple) -> tuple[tuple | None, str]:
        """The matrix of n's children, or None where the clause gives none, and its rule."""
        f = state.fields[n]
        if KINDS[n] == "Transform":
            return mul(above, transform_matrix(f)), "transform"
        if n == "B":
            axis = xm.normalize(f["axisOfRotation"])
            to = solve(above, VIEWER)
            flat = xm.sub(to, xm.scale(axis, xm.dot(to, axis)))
            z = xm.sub((0.0, 0.0, 1.0), xm.scale(axis, axis[2]))
            if xm.norm(flat) < 1e-2 * max(1.0, xm.norm(to)):
                return None, "billboard"        # the viewer is on the axis
            angle = math.atan2(xm.dot(axis, cross(z, flat)), xm.dot(z, flat))
            return mul(above, turn((*axis, angle))), "billboard"
        return above, ""

    def walk(self, state: State) -> tuple[dict, dict]:
        """Per box: (matrix, rules) where drawn. Per group: (matrix, shown, boxes in it)."""
        drawn, groups = {}, {}

        def visit(n, above, shown, why, placed) -> list[str]:
            if n in self.sizes:
                if shown:
                    drawn[n] = (above, why, placed)
                return [n]
            m, rule = self.matrix(state, n, above) if above is not None else (None, "")
            f = state.fields[n]
            kids = state.kids[n]
            if n == "W":
                i = f["whichChoice"]
                kids, why = (kids[i:i + 1] if i >= 0 else []), "chosen"
            elif n == "L":
                kids, why = kids[:1], "level"
            if KINDS[n] == "Transform" and 0.0 in f["scale"]:
                groups[n] = (m, shown, [])
                return []
            inside = []
            for c in kids:
                own = mul(m, move(self.inner["translation"])) if c == "X5" and m else m
                inside += visit(c, own, shown and f["visible"], why,
                                "transform" if c == "X5" else rule or placed)
            groups[n] = (m, shown, inside)
            return inside

        visit(self.order[0], IDENTITY, True, "drawn", "no-transform")
        return drawn, groups

    def missing(self, state: State, x: str) -> str:
        """The rule that keeps box or group x out of the picture. One that takes
        x out of the traversed tree goes before one that only hides it."""
        parents = {c: n for n, kids in state.kids.items() for c in kids}
        n, found, cut = x, "", ""
        while n in parents:
            up = parents[n]
            f, kids = state.fields[up], state.kids[up]
            if up == "W" and not (0 <= f["whichChoice"] < len(kids) and
                                  kids[f["whichChoice"]] == n):
                cut = "unchosen"
            elif up == "L" and kids[0] != n:
                cut = "level"
            elif KINDS[up] == "Transform" and 0.0 in f["scale"]:
                found = "zero-scale"
            elif not f["visible"]:
                found = "hidden"
            n = up
        if n != self.order[0]:
            last = state.last.get(n)
            return last if last in ("remove", "replace") else "unchosen"
        return cut or found

    def predict(self, sends) -> Prediction:
        p = Prediction()
        state = State(self.start.fields, self.start.kids)
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in range(self.clock.ticks):
            before = dict(state.last)
            for s in by_tick.get(k, []):
                self.apply(state, s)
            recent = {c for c, r in state.last.items() if before.get(c) != r}
            checks = p.frames.setdefault(k, [])
            drawn, groups = self.walk(state)
            for x in (*SHAPES, "IX"):
                if x not in drawn:
                    checks.append(FrameCheck(x, self.missing(state, x), "not drawn",
                                             lambda item: not item))
                    continue
                m, why, placed = drawn[x]
                if x in recent and state.last[x] in ("add", "replace"):
                    why = state.last[x]
                checks.append(FrameCheck(x, why, "drawn", bool))
                if x in recent and state.last[x] == "once":
                    checks.append(FrameCheck(f"{x}@2", "once", "drawn once", lambda item: not item))
                want = tuple(m[4 * r + c] for c in range(4) for r in range(4)) if m else None
                checks.append(FrameCheck(x, placed, f"world matrix {want}", lambda item, want=want:
                                         None if want is None else near(
                                             item.get("world"), want, max(map(abs, want)))))
            checks.append(FrameCheck("P", "proxy", "not drawn", lambda item: not item))
            for n in KINDS:
                checks.append(self.box_check(state, n, groups.get(n)))
        return p

    def box_check(self, state: State, n: str, group) -> FrameCheck:
        def check(rule, expected, test):
            return FrameCheck(n, rule, expected, test, "boundingBoxes")

        f = state.fields[n]
        if not f["bboxDisplay"]:
            return check("box-off", "no box", lambda item: not item)
        why = self.missing(state, n)
        if group is None and why not in ("zero-scale", "hidden"):
            return check(why, "no box", lambda item: not item)
        m, shown, inside = group or (None, False, [])
        if m is None or not shown or not inside:
            return check("box-empty", "anything", lambda item: None)
        rule = "box" if f["visible"] else "box-hidden"
        if f["bboxSize"] == DEFAULTS["bboxSize"]:
            if f["visible"]:
                return self.computed(state, n, check)
            return check(rule, "a box", bool)
        lo, hi = bounds([point(m, c) for c in corners(f["bboxCenter"], f["bboxSize"])])
        size = max(map(abs, (*lo, *hi)))
        return check(rule, f"box from {lo} to {hi}", lambda item:
                     near(item.get("worldMin"), lo, size) and near(item.get("worldMax"), hi, size))

    def computed(self, state: State, n: str, check) -> FrameCheck:
        """The box encloses every box drawn below n."""
        below, todo = set(), [n]
        while todo:
            c = todo.pop()
            below.add(c)
            todo += state.kids.get(c, [])
        points = [point(m, c) for x, (m, _, _) in self.walk(state)[0].items()
                  if x in below and m for c in corners((0.0, 0.0, 0.0), self.sizes[x])]
        if not points:
            return check("box-empty", "anything", lambda item: None)
        lo, hi = bounds(points)
        slack = 2e-5 * max(1.0, *map(abs, (*lo, *hi)))
        return check("box-computed", f"a box round {lo} to {hi}", lambda item: bool(item) and
                     all(a <= b + slack for a, b in zip(item["worldMin"], lo)) and
                     all(a >= b - slack for a, b in zip(item["worldMax"], hi)))


MODELS = [GroupingTree]
