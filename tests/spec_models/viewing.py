"""What the bound viewpoint shows (23.3.1, 23.4.4 to 23.4.7), read from the camera
the host is given.

ViewpointCamera binds and unbinds four viewpoints, one of them orthographic and
one in a ViewpointGroup, under a TELEPORT transition, edits their fields and
travels between the binds. ViewAllFraming looks at a random scene with viewAll.
ViewpointJump binds one viewpoint over another and unbinds it, with jump TRUE
or FALSE on each. ViewpointList reads which viewpoints of nested ViewpointGroups
are usable and listed as the viewer moves.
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
    VIEWS = "VO"

    def configure(self, rng: random.Random) -> None:
        def vec(reach):
            return tuple(rng.randint(-4 * reach, 4 * reach) / 4 for _ in range(3))

        self.view = rng.choice(self.VIEWS)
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
        return (f'<Group DEF="{name}"><NavigationInfo type=\'"EXAMINE"\' '
                f'transitionType=\'"TELEPORT"\'/><Viewpoint/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.place[0])}" '
                f'rotation="{encode("SFRotation", self.place[1])}">{self.view_xml(name)}'
                f'</Transform>{shapes}</Group>')

    def view_xml(self, name: str) -> str:
        fields = (f'position="{encode("SFVec3f", self.pose[0])}" '
                  f'orientation="{encode("SFRotation", self.pose[1])}" '
                  f'nearDistance="{self.near}" farDistance="{self.far}"')

        def on(v):
            return encode("SFBool", self.way == "bind" and v == self.view)

        return (f'<Viewpoint DEF="{name}_V" fieldOfView="{self.angle}" viewAll="{on("V")}" '
                f'{fields}/><OrthoViewpoint DEF="{name}_O" viewAll="{on("O")}" {fields}/>')

    def eye(self) -> tuple[tuple, float]:
        """The viewpoint's own place in the world, and how far off it may be."""
        return (xm.add(self.place[0], xm.rotate(xm.quat(self.place[1]), self.pose[0])), 6.4e-4)

    def center(self, middle: tuple):
        """The value centerOfRotation takes for a box centred at `middle`."""
        local = xm.rotate(xm.quat_conj(xm.quat(self.place[1])), xm.sub(middle, self.place[0]))
        return exact(local, scale=32.0)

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

        if not framed:
            eye, slack = self.eye()
            for k in (4, 9):
                p.frames[k] = [check("off", f"at {eye}", lambda c:
                                     xm.norm(xm.sub(c["position"], eye)) <= slack)]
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
        p.store(4, f"{self.view}.centerOfRotation", self.center(middle), "center")
        p.store(4, "V.fieldOfView", exact(self.angle), "same-angle")
        return p


class ViewpointJump(Model):
    """A viewpoint bound over another and unbound again, with jump TRUE or FALSE."""

    node = "OrthoViewpoint"
    root = "Group"
    parts = {"A": "Viewpoint", "V": "Viewpoint", "O": "OrthoViewpoint", "G": "GeoViewpoint"}
    outputs = {f"{v}.isBound": "SFBool" for v in "AVOG"}
    stored = outputs
    covers = (*(f"{v}.jump" for v in "AVOG"), *(f"{v}.isBound" for v in "AVOG"))
    rules = {
        "jump": Rule("23.3.1", "With jump TRUE a bind takes the view to the new viewpoint's position "
                     "and orientation."),
        "no-jump": Rule("23.3.1", "With jump FALSE a bind leaves the view unchanged."),
        "carried": Rule("23.3.1", "The view a bind left unchanged is an offset from the bound "
                        "viewpoint, and travels with it.", "reading"),
        "un-jump": Rule("23.3.1", "Unbinding returns the view to the next viewpoint with the relative "
                        "transform stored for it, when jump is TRUE on both."),
        "stay": Rule("23.3.1", "Unbinding leaves the view unchanged when jump is FALSE on both."),
        "whose-jump": Rule("23.3.1", "Which viewpoint's jump decides an unbind is stated twice, once "
                           "as the next one's and once as the unbound one's.", "open"),
        "bound": Rule("23.3.1", "isBound reports the bind and the unbind whatever jump is."),
    }
    solo = True
    navigation = True
    ticks = 12
    feed_ticks = tuple(range(12))
    clocks = [(8, 0.0), (16, 0.0)]
    BIND, MOVE, UNBIND = 2, 5, 9

    def configure(self, rng: random.Random) -> None:
        def pose():
            axis = rng.choice(((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (0.6, 0.0, 0.8)))
            return (tuple(rng.randint(-32, 32) / 4 for _ in range(3)),
                    (*axis, rng.randint(-10, 10) / 8))

        self.view = rng.choice("VOG")
        self.poses = {"A": pose(), "B": pose()}
        self.to = pose()[0]
        self.jumps = {"A": rng.random() < 0.6, "B": rng.random() < 0.5}
        self.sends.append(Send(self.BIND, f"{self.view}.set_bind", "SFBool", True))
        if self.view != "G" and rng.random() < 0.5:
            self.sends.append(Send(self.MOVE, f"{self.view}.position", "SFVec3f", self.to))
        for n, view in (("A", "A"), ("B", self.view)):
            if rng.random() < 0.4:
                self.sends.append(Send(rng.choice((3, 4, 6, 7)), f"{view}.jump", "SFBool",
                                       not self.jumps[n]))
        self.sends.append(Send(self.UNBIND, f"{self.view}.set_bind", "SFBool", False))

    # On the equator at longitude 0, east is +Y, up is +X and south is -Z.
    GROUND = 6378137.0

    @classmethod
    def ground(cls, v: tuple) -> tuple:
        """A vector of the GeoViewpoint's frame, x east, y up, z south, in the world's."""
        return (v[1], v[0], -v[2])

    def xml(self, name: str) -> str:
        def view(kind, tag, n, extra=""):
            at, turn = self.poses[n]
            return (f'<{kind} DEF="{name}_{tag}" jump="{encode("SFBool", self.jumps[n])}" '
                    f'orientation="{encode("SFRotation", turn)}" '
                    + (extra or f'position="{encode("SFVec3f", at)}"/>'))

        # A geocentric position on the X axis, where the frame's directions are the world's.
        geo = (f'geoSystem=\'"GC"\' position="{self.GROUND + self.poses["B"][0][0]!r} 0 0">'
               f'<GeoOrigin containerField="geoOrigin" geoSystem=\'"GC"\' '
               f'geoCoords="{self.GROUND!r} 0 0"/></GeoViewpoint>')
        return (f'<Group DEF="{name}"><NavigationInfo type=\'"EXAMINE"\' '
                f'transitionType=\'"TELEPORT"\'/>{view("Viewpoint", "A", "A")}'
                f'{view("Viewpoint", "V", "B")}{view("OrthoViewpoint", "O", "B")}'
                f'{view("GeoViewpoint", "G", "B", geo)}</Group>')

    def aimed(self, n: str, at: tuple) -> tuple[tuple, tuple, tuple]:
        """Viewpoint n's eye, view direction and up vector with its position at `at`."""
        turn = xm.quat(self.poses[n][1])
        ahead, up = xm.rotate(turn, (0.0, 0.0, -1.0)), xm.rotate(turn, (0.0, 1.0, 0.0))
        if n == "B" and self.view == "G":
            return (at[0], 0.0, 0.0), self.ground(ahead), self.ground(up)
        return at, ahead, up

    def predict(self, sends) -> Prediction:
        p = Prediction()
        jumps = dict(self.jumps)
        eye, ahead, up = self.aimed("A", self.poses["A"][0])
        at, bound, rule = self.poses["B"][0], "A", "jump"
        for v in "AVOG":
            p.initial[f"{v}.isBound"] = (exact(v == "A"), "bound")
        for k in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == k):
                field = s.field.split(".")[1]
                if field == "jump":
                    jumps["A" if s.field[0] == "A" else "B"] = s.value
                elif field == "position":
                    if bound == "B":
                        eye, rule = xm.add(eye, xm.sub(s.value, at)), "carried" if rule == "no-jump" \
                            else rule
                    at = s.value
                elif s.value:
                    bound, rule = "B", "jump" if jumps["B"] else "no-jump"
                    if jumps["B"]:
                        eye, ahead, up = self.aimed("B", at)
                elif bound == "B":
                    bound = "A"
                    if jumps["A"] != jumps["B"]:
                        rule = "whose-jump"
                    elif jumps["A"]:
                        rule = "un-jump"
                        eye, ahead, up = self.aimed("A", self.poses["A"][0])
                    else:
                        rule = "stay"
                if field == "set_bind":
                    p.emit(k, f"{self.view}.isBound", exact(s.value), "bound")
                    p.emit(k, "A.isBound", exact(not s.value), "bound")
            want = (eye, ahead, up)
            p.frames[k] = [FrameCheck(
                "", rule, f"at {eye}, facing {ahead}, up {up}",
                (lambda c: None) if rule == "whose-jump" else
                lambda c, want=want: all(near(c[key], v, 32.0) for key, v in
                                         zip(("position", "direction", "up"), want)), "camera")]
        return p


class ViewpointList(Model):
    """Which viewpoints of nested ViewpointGroups the viewpoint list shows and a user can choose."""

    node = "ViewpointGroup"
    root = "Group"
    parts = {"T": "Transform", "R": "ViewpointGroup", "S": "ViewpointGroup"}
    FIELDS = {"center": "SFVec3f", "size": "SFVec3f", "displayed": "SFBool"}
    covers = ("R.center", "R.size", "R.displayed", "S.center", "S.size", "S.displayed")
    rules = {
        "inside": Rule("23.4.7", "A group is usable while the viewer is inside the box of size about "
                       "center, in the group's coordinate system."),
        "outside": Rule("23.4.7", "Outside that box its viewpoints are neither usable nor on the "
                        "list."),
        "always": Rule("23.4.7", "With size 0 0 0 a group is always usable."),
        "hidden": Rule("23.4.7", "displayed FALSE takes a group's viewpoints off the list, and "
                       "leaves them usable.", "reading"),
        "nested": Rule("23.4.7", "A group within a group is usable, and on the list, only while "
                       "the outer one is.", "reading"),
    }
    solo = True
    navigation = True
    ticks = 20
    feed_ticks = tuple(range(20))
    clocks = [(8, 0.0), (16, 0.0)]

    def value(self, rng: random.Random, field: str):
        if field == "displayed":
            return rng.random() < 0.7
        if field == "center":
            return tuple(rng.randint(-12, 12) / 4 for _ in range(3))
        return (0.0, 0.0, 0.0) if rng.random() < 0.2 else \
            tuple(rng.choice((2.0, 4.0, 8.0, 16.0)) for _ in range(3))

    def configure(self, rng: random.Random) -> None:
        self.place = (tuple(rng.randint(-12, 12) / 4 for _ in range(3)),
                      (*rng.choice(((0.0, 1.0, 0.0), (0.6, 0.0, 0.8))), rng.randint(-10, 10) / 8))
        self.start = {g: {f: self.value(rng, f) for f in self.FIELDS} for g in "RS"}
        for k in range(self.clock.ticks):
            if k == 0 or rng.random() < 0.5:
                # Eighths off the quarter grid, away from the faces of a box; the
                # turn and the shift are undone by the group's own frame.
                local = tuple(rng.randint(-20, 20) / 4 + 0.0625 for _ in range(3))
                at = xm.add(self.place[0], xm.rotate(xm.quat(self.place[1]), local))
                self.sends.append(act(k, "viewer " + " ".join(xm.fmt32(c) for c in at) + " 0 0 1 0"))
            elif rng.random() < 0.6:
                field = rng.choice(list(self.FIELDS))
                self.sends.append(Send(k, f"{rng.choice('RS')}.{field}", self.FIELDS[field],
                                       self.value(rng, field)))

    def xml(self, name: str) -> str:
        def group(g, inner):
            attrs = "".join(f' {f}="{encode(self.FIELDS[f], v)}"' for f, v in self.start[g].items())
            return f'<ViewpointGroup DEF="{name}_{g}"{attrs}>{inner}</ViewpointGroup>'

        return (f'<Group DEF="{name}"><NavigationInfo/><Viewpoint position="0 0 0"/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.place[0])}" '
                f'rotation="{encode("SFRotation", self.place[1])}">'
                + group("R", f'<Viewpoint DEF="{name}_P"/>'
                        + group("S", f'<Viewpoint DEF="{name}_Q"/>'))
                + "</Transform></Group>")

    def predict(self, sends) -> Prediction:
        p = Prediction()
        groups = {g: dict(f) for g, f in self.start.items()}
        eye = (0.0, 0.0, 0.0)
        for k in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == k):
                if s.field == "viewer":
                    eye = tuple(map(float, s.value.split()[1:4]))
                else:
                    g, f = s.field.split(".")
                    groups[g][f] = s.value
            local = xm.rotate(xm.quat_conj(xm.quat(self.place[1])), xm.sub(eye, self.place[0]))

            def state(g):
                f = groups[g]
                if not any(f["size"]):
                    return True, "always"
                within = all(abs(x - c) < size / 2 for x, c, size in zip(local, f["center"], f["size"]))
                return within, "inside" if within else "outside"

            outer, rule = state("R")
            inner, inner_rule = state("S")
            checks = [("P", outer, groups["R"]["displayed"], rule)]
            if outer:
                checks.append(("Q", inner, groups["R"]["displayed"] and groups["S"]["displayed"],
                               inner_rule))
            else:
                checks.append(("Q", False, False, "nested"))
            p.frames[k] = []
            for view, usable, displayed, why in checks:
                p.frames[k].append(FrameCheck(
                    view, why, f"usable {usable}",
                    lambda v, usable=usable: v.get("usable") is usable, "viewpoints"))
                p.frames[k].append(FrameCheck(
                    view, why if displayed or not usable else "hidden",
                    f"listed {usable and displayed}",
                    lambda v, want=usable and displayed: v.get("listed") is want, "viewpoints"))
        return p


MODELS = [ViewpointCamera, ViewAllFraming, ViewpointJump, ViewpointList]
