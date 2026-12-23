"""What the bound viewpoint shows (23.3.1, 23.4.4 to 23.4.7), read from the camera
the host is given.

ViewpointCamera binds and unbinds four viewpoints, one of them orthographic and
one in a ViewpointGroup, under a TELEPORT transition, edits their fields and
travels between the binds. ViewAllFraming looks at a random scene with viewAll.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import FrameCheck, Model, Prediction, Rule, Send, act, encode, exact
from .grouping_tree import bounds, corners, near

VIEWS = ("A", "V", "O", "Q")
UNSET = -1.0


class ViewpointCamera(Model):
    node = "Viewpoint"
    root = "Group"
    parts = {"N": "NavigationInfo", "T": "Transform", "R": "ViewpointGroup",
             "A": "Viewpoint", "V": "Viewpoint", "O": "OrthoViewpoint", "Q": "Viewpoint"}
    covers = (*(f"{v}.{f}" for v in "VO" for f in
                ("position", "orientation", "fieldOfView", "nearDistance", "farDistance",
                 "retainUserOffsets")),
              "R.children", "R.displayed", "R.retainUserOffsets", "N.visibilityLimit")
    rules = {
        "pose": Rule("23.3.1", "The viewer is at the bound viewpoint's position and orientation in "
                     "its local coordinate system, as last set."),
        "travel": Rule("23.2.3", "Navigation moves the viewer relative to the bound viewpoint, so "
                       "the offset stays when the viewpoint moves."),
        "reset": Rule("23.3.1", "With retainUserOffsets FALSE a bind starts at the viewpoint's own "
                      "pose. The binding text states the reverse of the field's definition; the "
                      "model follows the definition.", "reading"),
        "retain": Rule("23.3.1", "With retainUserOffsets TRUE a viewpoint bound again keeps the "
                       "offset the viewer had when another one took its place.", "reading"),
        "group-retain": Rule("23.4.7", "retainUserOffsets TRUE on a ViewpointGroup does the same "
                             "for the viewpoints in it.", "reading"),
        "resume": Rule("23.3.1", "When the top viewpoint is unbound, the next one is bound with "
                       "the relative transform stored for it."),
        "popped": Rule("23.3.1", "Whether an unbound viewpoint keeps an offset for a later bind is "
                       "not stated.", "open"),
        "perspective": Rule("23.4.6", "A bound Viewpoint gives a perspective view of fieldOfView "
                            "radians."),
        "extents": Rule("23.4.5", "A bound OrthoViewpoint gives an orthographic view of the "
                        "extents in fieldOfView."),
        "near": Rule("23.3.1", "A positive nearDistance is the near clipping distance."),
        "far": Rule("23.3.1", "A positive farDistance is the far clipping distance, whatever "
                    "visibilityLimit is."),
        "limit": Rule("23.4.4", "With farDistance unset, visibilityLimit is the far clipping "
                      "distance.", "reading"),
        "clip-open": Rule("23.3.1", "The clipping distances are the browser's where no field "
                          "gives them.", "open"),
    }
    solo = True
    navigation = True
    ticks = 20
    feed_ticks = tuple(range(20))
    clocks = [(8, 0.0), (16, 0.0)]

    # ------------------------------------------------------------ configure

    def value(self, rng: random.Random, view: str, field: str):
        if field == "position":
            return tuple(rng.randint(-32, 32) / 4 for _ in range(3))
        if field == "orientation":
            axis = rng.choice(((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (0.6, 0.8, 0.0)))
            return (*axis, rng.randint(-10, 10) / 8)
        if field == "fieldOfView":
            if view == "O":
                return (-rng.randint(1, 16) / 2, -rng.randint(1, 16) / 2,
                        rng.randint(1, 16) / 2, rng.randint(1, 16) / 2)
            return rng.randint(2, 20) / 8
        if field == "nearDistance":
            return rng.choice((UNSET, 0.125, 0.5, 1.0))
        if field == "farDistance":
            return rng.choice((UNSET, 40.0, 96.0))
        return rng.random() < 0.5                       # retainUserOffsets

    def field_type(self, view: str, field: str) -> str:
        if field == "fieldOfView":
            return "SFVec4f" if view == "O" else "SFFloat"
        return {"position": "SFVec3f", "orientation": "SFRotation",
                "retainUserOffsets": "SFBool"}.get(field, "SFFloat")

    FIELDS = ("position", "orientation", "fieldOfView", "nearDistance", "farDistance",
              "retainUserOffsets")

    def configure(self, rng: random.Random) -> None:
        self.start = {v: {f: self.value(rng, v, f) for f in self.FIELDS} for v in VIEWS}
        self.speed = rng.choice((1.0, 2.0, 4.0))
        self.limit = rng.choice((0.0, 128.0, 256.0))
        self.place = (self.value(rng, "V", "position"), self.value(rng, "V", "orientation"))
        self.group_retain, self.displayed = rng.random() < 0.5, rng.random() < 0.5
        free = 1
        for k in range(1, self.clock.ticks - 1):
            pick = rng.random()
            if k >= free and pick < 0.3:
                move = rng.choice(((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0)))
                self.sends.append(act(k, "nav-move " + " ".join(map(str, move))))
                self.sends.append(act(k + 1, "nav-move 0 0 0"))
                free = k + 2
            elif pick < 0.65 and k >= free - 1:
                self.sends.append(Send(k, f"{rng.choice(VIEWS)}.set_bind", "SFBool",
                                       rng.random() < 0.7))
            elif k >= free:
                self.edit(rng, k)

    def edit(self, rng: random.Random, k: int) -> None:
        pick = rng.random()
        if pick < 0.1:
            self.sends.append(Send(k, "N.visibilityLimit", "SFFloat",
                                   rng.choice((0.0, 128.0, 256.0))))
        elif pick < 0.2:
            self.sends.append(Send(k, "R.displayed", "SFBool", rng.random() < 0.5))
        elif pick < 0.3:
            self.sends.append(Send(k, "R.retainUserOffsets", "SFBool", rng.random() < 0.5))
        else:
            view, field = rng.choice(VIEWS), rng.choice(self.FIELDS)
            self.sends.append(Send(k, f"{view}.{field}", self.field_type(view, field),
                                   self.value(rng, view, field)))

    def xml(self, name: str) -> str:
        def view(v):
            attrs = "".join(f' {f}="{encode(self.field_type(v, f), value)}"'
                            for f, value in self.start[v].items())
            return f'<{self.parts[v]} DEF="{name}_{v}"{attrs}/>'

        def flag(b):
            return encode("SFBool", b)

        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type=\'"FLY"\' '
                f'transitionType=\'"TELEPORT"\' speed="{self.speed}" '
                f'visibilityLimit="{self.limit}"/>{view("A")}'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.place[0])}" '
                f'rotation="{encode("SFRotation", self.place[1])}">{view("V")}{view("O")}'
                f'<ViewpointGroup DEF="{name}_R" displayed="{flag(self.displayed)}" '
                f'retainUserOffsets="{flag(self.group_retain)}">{view("Q")}</ViewpointGroup>'
                '</Transform></Group>')

    # ------------------------------------------------------------- the clause

    def predict(self, sends) -> Prediction:
        p = Prediction()
        fields = {v: dict(f) for v, f in self.start.items()}
        limit, group_retain = self.limit, self.group_retain
        stack = ["A"]                                   # the top first
        stored = {v: (0.0, 0.0, 0.0) for v in VIEWS}    # None: not stated
        offset, why = (0.0, 0.0, 0.0), "pose"
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        move = (0.0, 0.0)
        for k in range(self.clock.ticks):
            for s in by_tick.get(k, []):
                if s.field == "nav-move":
                    forward, right, _ = map(float, s.value.split()[1:])
                    move = (forward, right)
                    continue
                n, f = s.field.split(".")
                if f == "set_bind":
                    if s.value and stack[:1] != [n]:
                        if stack:
                            stored[stack[0]] = offset
                        stack = [n, *(v for v in stack if v != n)]
                        if fields[n]["retainUserOffsets"] or (n == "Q" and group_retain):
                            offset = stored[n]
                            why = ("popped" if offset is None else "retain"
                                   if fields[n]["retainUserOffsets"] else "group-retain")
                        else:
                            offset, why = (0.0, 0.0, 0.0), "reset"
                    elif not s.value and n in stack:
                        top = stack[0] == n
                        stack.remove(n)
                        stored[n] = None
                        if top and stack:
                            offset, why = stored[stack[0]], "resume"
                elif n == "N":
                    limit = s.value
                elif f == "retainUserOffsets" and n == "R":
                    group_retain = s.value
                elif n in fields:
                    fields[n][f] = s.value
            if not stack:
                # With no bound viewpoint the view is the default one's; a later
                # bind starts a new stack.
                offset = None
                continue
            if any(move) and offset is not None:
                step = self.speed / self.clock.fps
                offset = xm.add(offset, (move[1] * step, 0.0, -move[0] * step))
                why = "travel"
            p.frames[k] = self.camera(stack[0], fields[stack[0]], offset, why, limit)
        return p

    def camera(self, view: str, f: dict, offset, why: str, limit: float) -> list[FrameCheck]:
        def check(rule, expected, test):
            return FrameCheck("", rule, expected, test, "camera")

        turn = xm.quat(f["orientation"])
        out = []
        if offset is None:
            out.append(check("popped", "any place", lambda c: None))
        else:
            eye = xm.add(f["position"], xm.rotate(turn, offset))
            if view != "A":
                outer = xm.quat(self.place[1])
                eye, turn = (xm.add(self.place[0], xm.rotate(outer, eye)),
                             xm.quat_mul(outer, turn))
            out.append(check(why, f"at {eye}", lambda c: near(c["position"], eye, 32.0)))
        if offset is None and view != "A":
            turn = xm.quat_mul(xm.quat(self.place[1]), turn)
        ahead, up = xm.rotate(turn, (0.0, 0.0, -1.0)), xm.rotate(turn, (0.0, 1.0, 0.0))
        out.append(check("pose", f"facing {ahead}, up {up}", lambda c:
                         near(c["direction"], ahead, 4.0) and near(c["up"], up, 4.0)))
        fov = f["fieldOfView"]
        if view == "O":
            out.append(check("extents", f"extents {fov}", lambda c: c["ortho"] and
                             near(c["orthoFieldOfView"], fov, 1.0)))
        else:
            out.append(check("perspective", f"fieldOfView {fov}", lambda c: not c["ortho"] and
                             near([c["fieldOfView"]], [fov], 1.0)))
        for key, rule, want in (
                ("nearPlane", "near", f["nearDistance"]), ("farPlane", "far", f["farDistance"])):
            if want <= 0 and rule == "far" and limit > 0:
                rule, want = "limit", limit
            if want <= 0:
                out.append(check("clip-open", "any distance", lambda c: None))
            else:
                out.append(check(rule, f"{key} {want}", lambda c, key=key, want=want:
                                 near([c[key]], [want], want)))
        return out


class ViewAllFraming(Model):
    node = "Viewpoint"
    root = "Group"
    parts = {"T": "Transform", "V": "Viewpoint", "O": "OrthoViewpoint"}
    covers = ("V.viewAll", "O.viewAll", "V.centerOfRotation", "O.centerOfRotation")
    stored = {"V.centerOfRotation": "SFVec3f", "O.centerOfRotation": "SFVec3f",
              "V.fieldOfView": "SFFloat"}
    rules = {
        "aim": Rule("23.4.6", "With viewAll TRUE the view turns to the centre of the bounding box "
                    "of the visible scene."),
        "fit": Rule("23.4.6", "The position is moved until the whole box is inside the field of "
                    "view."),
        "fit-ortho": Rule("23.4.5", "The extents in fieldOfView are changed to hold the whole "
                          "box."),
        "clip": Rule("23.4.6", "The clipping distances leave the box in view."),
        "center": Rule("23.4.6", "centerOfRotation is set to the centre of the box, in the "
                       "viewpoint's coordinate system."),
        "same-angle": Rule("23.4.6", "A Viewpoint's fieldOfView is not changed."),
        "off": Rule("23.4.6", "Without viewAll the viewpoint's own pose is used."),
        "turned-off": Rule("23.4.6", "Setting viewAll from TRUE to FALSE does not move the view."),
    }
    solo = True
    navigation = True
    ticks = 10
    feed_ticks = (0, 4, 9)
    clocks = [(8, 0.0), (16, 0.0)]
    CHANGE = 2

    def configure(self, rng: random.Random) -> None:
        def vec(reach):
            return tuple(rng.randint(-4 * reach, 4 * reach) / 4 for _ in range(3))

        self.view = rng.choice("VO")
        self.way = rng.choice(("bind", "bind", "set", "off"))
        self.boxes = [(vec(20), tuple(rng.randint(1, 24) / 4 for _ in range(3)), i == 0 or
                       rng.random() < 0.7) for i in range(rng.randint(1, 4))]
        self.place = (vec(6), (0.0, 1.0, 0.0, rng.choice((0.0, 0.75, -2.0))))
        self.pose = (vec(8), (*rng.choice(((0.0, 1.0, 0.0), (0.6, 0.8, 0.0))),
                              rng.randint(-6, 6) / 8))
        self.angle = rng.choice((0.5, 0.785398, 1.25))
        self.near, self.far = rng.choice((UNSET, 0.25)), rng.choice((UNSET, 24.0))
        if self.way in ("bind", "off"):
            self.sends.append(Send(self.CHANGE, f"{self.view}.set_bind", "SFBool", True))
        else:
            self.sends.append(Send(1, f"{self.view}.set_bind", "SFBool", True))
            self.sends.append(Send(self.CHANGE, f"{self.view}.viewAll", "SFBool", True))
        if self.way != "off" and rng.random() < 0.5:
            self.sends.append(Send(6, f"{self.view}.viewAll", "SFBool", False))

    def xml(self, name: str) -> str:
        shapes = "".join(
            f'<Transform translation="{encode("SFVec3f", at)}">'
            f'<Shape visible="{encode("SFBool", shown)}"><Box size="{encode("SFVec3f", size)}"/>'
            '</Shape></Transform>' for at, size, shown in self.boxes)
        fields = (f'position="{encode("SFVec3f", self.pose[0])}" '
                  f'orientation="{encode("SFRotation", self.pose[1])}" '
                  f'nearDistance="{self.near}" farDistance="{self.far}"')

        def on(v):
            return encode("SFBool", self.way == "bind" and v == self.view)

        return (f'<Group DEF="{name}"><NavigationInfo type=\'"EXAMINE"\' '
                f'transitionType=\'"TELEPORT"\'/><Viewpoint/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.place[0])}" '
                f'rotation="{encode("SFRotation", self.place[1])}">'
                f'<Viewpoint DEF="{name}_V" fieldOfView="{self.angle}" viewAll="{on("V")}" '
                f'{fields}/><OrthoViewpoint DEF="{name}_O" viewAll="{on("O")}" {fields}/>'
                f'</Transform>{shapes}</Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        bound = any(s.field.endswith("set_bind") for s in sends)
        framed = bound and (self.way == "bind" or any(
            s.field.endswith("viewAll") and s.value for s in sends))
        cleared = any(s.field.endswith("viewAll") and not s.value for s in sends)
        if not bound:
            return p

        def check(rule, expected, test):
            return FrameCheck("", rule, expected, test, "camera")

        outer = xm.quat(self.place[1])
        if not framed:
            eye = xm.add(self.place[0], xm.rotate(outer, self.pose[0]))
            for k in (4, 9):
                p.frames[k] = [check("off", f"at {eye}", lambda c: near(c["position"], eye, 32.0))]
            return p
        points = [c for at, size, shown in self.boxes if shown for c in corners(at, size)]
        lo, hi = bounds(points)
        points = corners(xm.scale(xm.add(lo, hi), 0.5), xm.sub(hi, lo))
        middle = xm.scale(xm.add(lo, hi), 0.5)
        reach = max(1.0, xm.norm(xm.sub(hi, lo)))

        def frame(c):
            """Each corner's distance to the right, up and ahead of the eye."""
            ahead, up = c["direction"], c["up"]
            right = (ahead[1] * up[2] - ahead[2] * up[1], ahead[2] * up[0] - ahead[0] * up[2],
                     ahead[0] * up[1] - ahead[1] * up[0])
            return [tuple(xm.dot(xm.sub(q, c["position"]), a) for a in (right, up, ahead))
                    for q in (middle, *points)]

        def aims(c):
            x, y, z = frame(c)[0]
            return z > 0 and math.hypot(x, y) <= 1e-3 * max(reach, z)

        def fits(c):
            t = math.tan(self.angle / 2) * (1 + 1e-4)
            return all(max(abs(x), abs(y)) <= t * z for x, y, z in frame(c)[1:])

        def holds(c):
            e, s = c["orthoFieldOfView"], 1e-3 * reach
            return all(e[0] - s <= x <= e[2] + s and e[1] - s <= y <= e[3] + s
                       for x, y, _ in frame(c)[1:])

        def clips(c):
            s = 1e-3 * reach
            return all(c["nearPlane"] - s <= z and (c["farPlane"] <= 0 or z <= c["farPlane"] + s)
                       for _, _, z in frame(c)[1:])

        for k in (4, 9):
            p.frames[k] = [
                check("turned-off" if cleared and k > 6 else "aim", f"aimed at {middle}", aims),
                check("fit", "the box in the field of view", fits) if self.view == "V" else
                check("fit-ortho", "the box in the extents", holds),
                check("clip", "the box between the clipping planes", clips)]
        local = xm.rotate(xm.quat_conj(outer), xm.sub(middle, self.place[0]))
        p.store(4, f"{self.view}.centerOfRotation", exact(local, scale=32.0), "center")
        p.store(4, "V.fieldOfView", exact(self.angle), "same-angle")
        return p


MODELS = [ViewpointCamera, ViewAllFraming]
