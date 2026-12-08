"""Grouping spec models: Switch (clause 10) and Billboard (23.4.1).

SwitchChoice watches which child a Switch traverses through TouchSensors on
boxes in each child: the pointer is pointed at one box at a time, so a
sensor's isOver says whether its child is chosen. A BooleanToggle inside one
child shows that events still flow under a choice that is not traversed.

BillboardFacing finds where a Billboard turned its children by pointing from
the viewer at the place the clause puts a small box beside the billboard's
axis, and at the place it would be if the billboard had not turned.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import ANY, NEVER, OPEN, Model, Prediction, Rule, Send, act, encode, exact

CHILDREN = 3
SPACING = 3.0           # the boxes sit at x = 0, 3, 6, two units wide
EMPTY = (-6.0, 0.0, 10.0)


class SwitchChoice(Model):
    """A Switch of three children, each a TouchSensor on a box."""

    node = "Switch"
    root = "Group"
    parts = {"S": "Switch", "T0": "TouchSensor", "T1": "TouchSensor", "T2": "TouchSensor",
             "B": "BooleanToggle"}
    outputs = {"S.whichChoice": "SFInt32", "T0.isOver": "SFBool", "T1.isOver": "SFBool",
               "T2.isOver": "SFBool", "B.toggle": "SFBool"}
    stored = {"S.whichChoice": "SFInt32"}
    covers = ("S.whichChoice", "S.children")
    rules = {
        "chosen": Rule("10.4.3", "The Switch traverses the child whichChoice names, so the "
                       "pointer over that child's box sets its TouchSensor's isOver TRUE."),
        "none": Rule("10.4.3", "A negative whichChoice, or one past the last child, chooses "
                     "nothing, and a child not chosen is not traversed, so the pointer over "
                     "its box sets no isOver."),
        "off": Rule("20.4.4", "isOver FALSE is sent when the pointer leaves the geometry of "
                    "a sensor it was over."),
        "events": Rule("10.4.3", "Nodes under a Switch send and receive events whatever "
                       "whichChoice is."),
        "echo": Rule("4.4.2.2", "Setting whichChoice stores the value and sends it as "
                     "whichChoice_changed."),
        "stored": Rule("4.4.2.2", "whichChoice reads back as the last value set, or the "
                       "scene's value."),
        "quiet": Rule("20.4.4", "A pointer that is over no box sets no isOver."),
    }
    solo = True         # one pointer per scene
    ticks = 24

    def configure(self, rng: random.Random) -> None:
        self.choice = rng.choice([-1, 0, 1, 2, 3, 4])
        self.toggle_in = rng.randrange(CHILDREN)
        self.offset = tuple(float(rng.randint(-4, 4)) / 2 for _ in range(2)) + (0.0,)
        choice = self.choice
        # Odd ticks point at empty space, and may change whichChoice to another
        # value; even ticks point at one box. So a choice never changes under a
        # pointer that rests on a box.
        for k in range(1, self.clock.ticks):
            if k % 2:
                self.sends.append(act(k, self.ray(EMPTY)))
                if rng.random() < 0.45:
                    choice = rng.choice([c for c in (-1, 0, 1, 2, 3, 5) if c != choice])
                    self.sends.append(Send(k, "S.whichChoice", "SFInt32", str(choice)))
            else:
                j = rng.randrange(CHILDREN)
                self.sends.append(act(k, self.ray((SPACING * j, rng.uniform(-0.6, 0.6),
                                                   10.0))))
            if rng.random() < 0.15:
                self.sends.append(Send(k, "B.set_boolean", "SFBool", "true"))

    def ray(self, at: tuple) -> str:
        x, y, z = xm.add(at, self.offset)
        return "pointer " + " ".join(xm.fmt32(c) for c in (x, y, z, 0.0, 0.0, -1.0))

    def xml(self, name: str) -> str:
        kids = []
        for j in range(CHILDREN):
            toggle = f'<BooleanToggle DEF="{name}_B"/>' if j == self.toggle_in else ""
            kids.append(f'<Transform translation="{xm.fmt32(SPACING * j)} 0 0">'
                        f'<TouchSensor DEF="{name}_T{j}"/>'
                        f'<Shape><Box size="2 2 2"/></Shape>{toggle}</Transform>')
        x, y, _ = self.offset
        return (f'<Group DEF="{name}"><Transform translation="{xm.fmt32(x)} {xm.fmt32(y)} 0">'
                f'<Switch DEF="{name}_S" whichChoice="{self.choice}">{"".join(kids)}</Switch>'
                f'</Transform></Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        choice, toggle = self.choice, False
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        over = None                     # the sensor the pointer is over
        for k in range(self.clock.ticks):
            target = None
            for s in by_tick.get(k, []):
                if s.field == "S.whichChoice":
                    choice = int(s.value)
                    p.emit(k, "S.whichChoice", exact(choice), "echo")
                elif s.field == "B.set_boolean":
                    toggle = not toggle
                    p.emit(k, "B.toggle", exact(toggle), "events")
                elif s.value.startswith("pointer "):
                    x = float(s.value.split()[1]) - self.offset[0]
                    j = round(x / SPACING)
                    target = j if 0 <= j < CHILDREN and abs(x - SPACING * j) < 1.0 else None
            now = target if target is not None and target == choice else None
            for j in range(CHILDREN):
                field = f"T{j}.isOver"
                if now == j and over != j:
                    p.emit(k, field, exact(True), "chosen")
                elif over == j and now != j:
                    p.emit(k, field, exact(False), "off")
                elif target == j:
                    p.emit(k, field, ANY, "none", NEVER)
                elif over != j:
                    p.emit(k, field, ANY, "quiet", NEVER)
            over = now
            p.store(k, "S.whichChoice", exact(choice), "stored")
        return p


def cross(a, b) -> tuple:
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def billboard_x(axis, to_viewer, viewer_up) -> tuple:
    """Where the billboard's turn takes its local X axis, in its local frame
    (23.4.1). The axes drawn here are perpendicular to local Z."""
    if any(axis):
        a = xm.normalize(axis)
        # Z turns about the axis into the plane of the axis and the viewer,
        # on the viewer's side.
        z = xm.normalize(xm.sub(to_viewer, xm.scale(a, xm.dot(to_viewer, a))))
        zero = (0.0, 0.0, 1.0)
        angle = math.atan2(xm.dot(a, cross(zero, z)), xm.dot(zero, z))
        return xm.rotate(xm.quat((*a, angle)), (1.0, 0.0, 0.0))
    z = xm.normalize(to_viewer)
    y = xm.normalize(xm.sub(viewer_up, xm.scale(z, xm.dot(viewer_up, z))))
    return cross(y, z)


def passes_clear(origin, target, box, clearance: float = 1.0) -> bool:
    """Whether the ray from origin through target stays `clearance` from box."""
    d = xm.normalize(xm.sub(target, origin))
    t = max(0.0, xm.dot(xm.sub(box, origin), d))
    return xm.norm(xm.sub(box, xm.add(origin, xm.scale(d, t)))) > clearance


class BillboardFacing(Model):
    """A Billboard holding a TouchSensor on a small box beside its origin."""

    node = "Billboard"
    root = "Group"
    parts = {"N": "NavigationInfo", "V": "Viewpoint", "W": "Viewpoint", "T": "Transform",
             "B": "Billboard", "S": "TouchSensor"}
    outputs = {"S.isOver": "SFBool"}
    covers = ("B.axisOfRotation",)
    rules = {
        "face": Rule("23.4.1", "The children's local Z axis turns about axisOfRotation into "
                     "the plane of the axis and the billboard-to-viewer vector, towards the "
                     "viewer, so the box is where that turn puts it."),
        "unturned": Rule("23.4.1", "Where the box would be without the turn, the pointer "
                         "finds nothing."),
        "align": Rule("23.4.1", "With axisOfRotation 0 0 0 the local Z axis points at the "
                      "viewer and the local Y axis is the viewer's Y axis, made "
                      "perpendicular to Z.", "reading"),
        "rebind": Rule("23.4.1", "After the viewer moves the billboard faces the new "
                       "position."),
        "off": Rule("20.4.4", "isOver FALSE is sent when the pointer leaves the geometry of "
                    "a sensor it was over."),
    }
    solo = True
    ticks = 12
    BIND = 5

    def configure(self, rng: random.Random) -> None:
        self.axis = rng.choice([(0.0, 1.0, 0.0), (0.0, 1.0, 0.0), (1.0, 0.0, 0.0),
                                (0.6, 0.8, 0.0), (0.0, 0.0, 0.0)])
        self.t_pos = tuple(float(rng.randint(-4, 4)) for _ in range(3))
        self.t_yaw = rng.choice([0.0, 0.0, 0.6, -1.2])
        self.offset = rng.choice([2.0, 3.0])

        def viewer():
            while True:
                v = (rng.uniform(-12, 12), rng.uniform(-6, 6), rng.uniform(-12, 12))
                local = self.to_local(v)
                a = self.axis
                if any(a):
                    along = xm.dot(local, xm.normalize(a))
                    if xm.norm(xm.sub(local, xm.scale(xm.normalize(a), along))) > 6.0:
                        return v
                elif xm.norm(local) > 6.0 and abs(xm.normalize(local)[1]) < 0.8:
                    return v
        self.v1 = viewer()
        self.v2 = viewer()
        self.yaw1 = rng.choice([0.0, 0.7, -2.0])
        self.yaw2 = rng.choice([0.0, 1.5])
        # The pointer: the unturned spot, the box, away; then the second viewpoint
        # is bound; the box seen from there, away, the first box's spot.
        self.sends.append(Send(self.BIND, "W.set_bind", "SFBool", "true"))
        for k, kind in ((1, "unturned1"), (2, "box1"), (3, "away"), (7, "box2"), (8, "away"),
                        (9, "box1-from2")):
            self.sends.append(act(k, self.ray(kind)))

    # ---- frames

    def to_local(self, p) -> tuple:
        q = xm.quat((0.0, 1.0, 0.0, -self.t_yaw))
        return xm.rotate(q, xm.sub(p, self.t_pos))

    def to_world(self, p) -> tuple:
        return xm.add(self.t_pos, xm.rotate(xm.quat((0.0, 1.0, 0.0, self.t_yaw)), p))

    def box_at(self, viewer, yaw) -> tuple:
        local = self.to_local(viewer)
        up = xm.rotate(xm.quat((0.0, 1.0, 0.0, -self.t_yaw)),
                       xm.rotate(xm.quat((0.0, 1.0, 0.0, yaw)), (0.0, 1.0, 0.0)))
        x = billboard_x(self.axis, local, up)
        return self.to_world(xm.scale(x, self.offset))

    def unturned(self) -> tuple:
        return self.to_world((self.offset, 0.0, 0.0))

    def ray(self, kind: str) -> str:
        if kind == "away":
            origin, target = self.v1, xm.add(self.v1, (0.0, 50.0, 0.0))
        elif kind == "unturned1":
            origin, target = self.v1, self.unturned()
        elif kind == "box1":
            origin, target = self.v1, self.box_at(self.v1, self.yaw1)
        elif kind == "box2":
            origin, target = self.v2, self.box_at(self.v2, self.yaw2)
        else:
            origin, target = self.v2, self.box_at(self.v1, self.yaw1)
        d = xm.normalize(xm.sub(target, origin))
        return "pointer " + " ".join(xm.fmt32(c) for c in (*origin, *d))

    def xml(self, name: str) -> str:
        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type=\'"NONE"\' '
                f'transitionType=\'"TELEPORT"\'/>'
                f'<Viewpoint DEF="{name}_V" position="{encode("SFVec3f", self.v1)}" '
                f'orientation="0 1 0 {xm.fmt32(self.yaw1)}"/>'
                f'<Viewpoint DEF="{name}_W" position="{encode("SFVec3f", self.v2)}" '
                f'orientation="0 1 0 {xm.fmt32(self.yaw2)}"/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.t_pos)}" '
                f'rotation="0 1 0 {xm.fmt32(self.t_yaw)}">'
                f'<Billboard DEF="{name}_B" axisOfRotation="{encode("SFVec3f", self.axis)}">'
                f'<Transform translation="{xm.fmt32(self.offset)} 0 0">'
                f'<TouchSensor DEF="{name}_S"/><Shape><Box size="0.6 0.6 0.6"/></Shape>'
                f'</Transform></Billboard></Transform></Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        rays = {s.tick: s.value for s in sends if s.value.startswith("pointer ")}
        bound = any(s.field == "W.set_bind" for s in sends)
        main = "align" if not any(self.axis) else "face"
        b1, b2 = self.box_at(self.v1, self.yaw1), self.box_at(self.v2, self.yaw2)
        # A miss is predicted only where the ray passes well clear of the box
        # where it really is (half its diagonal is 0.52).
        apart = passes_clear(self.v1, self.unturned(), b1)
        moved = passes_clear(self.v2, b1, b2)
        over = False
        for k in range(self.clock.ticks):
            text = rays.get(k)
            hit = None
            if text == self.ray("unturned1"):
                hit = False if apart else None
                rule = "unturned"
            elif text == self.ray("box1") and k < self.BIND:
                hit, rule = True, main
            elif text == self.ray("box2") and bound:
                hit, rule = True, "rebind"
            elif text == self.ray("box1-from2") and bound:
                hit = False if moved else None
                rule = "rebind"
            elif text is not None and text.endswith(" 0 1 0"):
                hit, rule = False, "off"
            if hit is None:
                if text is not None and text.startswith("pointer"):
                    p.emit(k, "S.isOver", ANY, "unturned", OPEN)
                    over = None
                continue
            if over is None:
                p.emit(k, "S.isOver", ANY, "unturned", OPEN)
                over = hit
                continue
            if hit and not over:
                if main == "align" and rule == "rebind":
                    p.note("align")
                p.emit(k, "S.isOver", exact(True), rule)
            elif over and not hit:
                p.emit(k, "S.isOver", exact(False), "off")
            elif not hit:
                p.emit(k, "S.isOver", ANY, rule, NEVER)
            over = hit
        return p


MODELS = [SwitchChoice, BillboardFacing]
