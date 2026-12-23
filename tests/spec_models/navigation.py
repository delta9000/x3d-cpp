"""Navigation component (ISO/IEC 19775-1 clause 23), read from the clause.

23.4.3 gives the LOD step function over the distance from the viewer, in the
LOD's own coordinate system, to its centre. A case is a Viewpoint at the
origin, so that the runner's viewer pose is the viewer's place in the world,
and an LOD inside a Transform that moves, turns and scales it.

23.4.4 gives the NavigationInfo type list, speed and its scaling by the bound
viewpoint's transformation. FlyNavigation drives the runner's SDK navigation
and reads the viewer's position from a ProximitySensor that encloses the
world (22.4.1). LookatNavigation clicks a box under LOOKAT, from a Viewpoint in
a moved and turned Transform, and reads where the view ends the same way.
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass

from . import x3dmath as xm
from .framework import (
    ANY,
    MAY,
    MUST,
    NEVER,
    OPEN,
    Model,
    Prediction,
    Relative,
    Rule,
    Send,
    Want,
    act,
    encode,
    exact,
)


class LodLevels(Model):
    node = "LOD"
    root = "Group"
    parts = {"V": "Viewpoint", "T": "Transform", "L": "LOD"}
    outputs = {"L.level_changed": "SFInt32"}
    covers = ("L.range", "L.center", "L.level_changed", "L.forceTransitions")
    rules = {
        "level": Rule("23.4.3", "The level shown is L(d) for the distance d from the viewer, in "
                      "the LOD's coordinate system, to its centre; level_changed sends it when "
                      "it is activated."),
        "scale": Rule("23.4.3", "The distance is measured in the LOD's coordinate system, "
                      "including any scaling transformations."),
        "steady": Rule("23.4.3", "No level_changed is sent while the level shown stays the same.",
                       "reading"),
        "extra": Rule("23.4.3", "Levels beyond one more than the number of ranges are ignored."),
        "too-few": Rule("23.4.3", "With fewer levels than ranges plus one, the last level is "
                        "shown for the lower levels of detail, and level_changed gives its "
                        "index.", "reading"),
        "first": Rule("23.4.3", "The level first shown is activated in the first frame, so "
                      "level_changed sends it then.", "reading"),
        "forced": Rule("23.4.3", "After initial activation, forceTransitions TRUE "
                       "visits each intervening level on successive SDK frames.", "reading"),
    }
    solo = True
    ticks = 24

    def configure(self, rng: random.Random) -> None:
        n = rng.randint(1, 4)
        ranges, r = [], 0.0
        for _ in range(n):
            r += rng.choice([0.5, 1.0, 2.0, 3.0, 4.0])
            ranges.append(r)
        self.ranges = ranges
        self.forced = rng.random() < 0.75
        pick = rng.random()
        self.levels = n + 1 if pick < 0.7 else (rng.randint(1, n) if pick < 0.85
                                                 else n + 1 + rng.randint(1, 2))
        self.center = tuple(float(rng.randint(-8, 8)) / 4 for _ in range(3))
        self.translation = tuple(float(rng.randint(-16, 16)) / 4 for _ in range(3))
        axis = rng.choice([(0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.6, 0.0, 0.8)])
        self.rotation = (*axis, rng.choice([0.0, 0.5, 1.25, 3.0]))
        self.scale = rng.choice([(1.0, 1.0, 1.0), (2.0, 2.0, 2.0), (0.5, 0.5, 0.5),
                                 (1.0, 2.0, 0.5), (3.0, 1.0, 1.0)])
        self.dists: dict[int, float] = {}
        for k in range(self.clock.ticks):
            if k and rng.random() < 0.55:
                continue
            level = rng.randint(0, n)
            lo = ranges[level - 1] if level else 0.0
            hi = ranges[level] if level < n else ranges[-1] * 2.5
            d = lo + (hi - lo) * rng.uniform(0.1, 0.9)
            u = [rng.gauss(0.0, 1.0) for _ in range(3)]
            norm = math.sqrt(sum(c * c for c in u)) or 1.0
            local = tuple(c + d * x / norm for c, x in zip(self.center, u))
            scaled = tuple(s * x for s, x in zip(self.scale, local))
            world = tuple(t + x for t, x in zip(self.translation, xm.rotate(xm.quat(self.rotation), scaled)))
            self.dists[k] = d
            self.sends.append(act(k, "viewer " + " ".join(xm.fmt32(c) for c in world)
                                  + " 0 0 1 0"))

    def xml(self, name: str) -> str:
        kids = "<Group/>" * self.levels
        return (f'<Group DEF="{name}"><Viewpoint DEF="{name}_V" position="0 0 0"/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.translation)}" '
                f'rotation="{encode("SFRotation", self.rotation)}" '
                f'scale="{encode("SFVec3f", self.scale)}">'
                f'<LOD DEF="{name}_L" forceTransitions="{str(self.forced).lower()}" '
                f'center="{encode("SFVec3f", self.center)}" '
                f'range="{encode("MFFloat", self.ranges)}">{kids}</LOD></Transform></Group>')

    def level(self, d: float) -> tuple[int, str | None]:
        """The index shown for distance d, and the reading rule it rests on."""
        step = sum(1 for r in self.ranges if d >= r)
        if step >= self.levels:
            return self.levels - 1, "too-few"
        return step, ("extra" if self.levels > len(self.ranges) + 1 else None)

    def predict(self, sends) -> Prediction:
        p = Prediction()
        shown = None
        scaled = self.scale != (1.0, 1.0, 1.0)
        initial_eye = xm.rotate(xm.quat_conj(xm.quat(self.rotation)),
                                tuple(-x for x in self.translation))
        distance = math.dist(tuple(x / s for x, s in zip(initial_eye, self.scale)),
                             self.center)
        poses = {send.tick: self.dists[send.tick] for send in sends}
        for k in range(self.clock.ticks):
            distance = poses.get(k, distance)
            destination, why = self.level(distance)
            notes = [r for r in (why, "scale" if scaled else None) if r]
            for rule in notes:
                p.note(rule)
            index = destination
            if shown is None:
                p.emit(k, "L.level_changed", exact(index), "first")
            elif self.forced and abs(destination - shown) > 1:
                index = shown + (1 if destination > shown else -1)
                p.emit(k, "L.level_changed", exact(index), "forced")
            elif index != shown:
                p.emit(k, "L.level_changed", exact(index), "level")
            else:
                p.emit(k, "L.level_changed", ANY, "steady", NEVER)
            shown = index
        return p


NAV_TYPES = ["ANY", "WALK", "EXAMINE", "FLY", "LOOKAT", "NONE", "EXPLORE"]


def first_type(types: list[str]) -> str:
    """23.4.4: the first recognized type is the initial one; none recognized is ANY."""
    for name in types:
        if name in NAV_TYPES:
            return name
    return "ANY"


class FlyNavigation(Model):
    """Travel under the bound NavigationInfo, seen through a ProximitySensor."""

    node = "NavigationInfo"
    root = "Group"
    parts = {"N": "NavigationInfo", "T": "Transform", "V": "Viewpoint", "P": "ProximitySensor"}
    outputs = {"P.position_changed": "SFVec3f", "P.orientation_changed": "SFRotation"}
    covers = ("N.type", "N.speed")
    rules = {
        "speed": Rule("23.4.4", "Travel is at speed base units per second, scaled by the bound "
                      "viewpoint's transformation hierarchy."),
        "still": Rule("23.4.4", "With speed zero the avatar's position is stationary."),
        "none": Rule("23.4.4", "NONE as the first supported type disables browser navigation."),
        "type-open": Rule("23.4.4", "What a move does under EXAMINE, LOOKAT, EXPLORE, WALK or "
                          "ANY is the browser's user interface.", "open"),
        "fly-axes": Rule("23.4.4", "Under FLY, forward travel is along the view direction, "
                         "right along the view's +X and up along the viewpoint coordinate "
                         "system's +Y (23.3.1); keys 1 to 4 travel forward, back, left and "
                         "right.", "reading"),
        "held": Rule("23.4.4", "Every tick at which a move is held travels one tick's worth; "
                     "the tick that releases it does not.", "reading"),
        "turn": Rule("22.4.1", "Travel that does not turn the view sends no "
                     "orientation_changed."),
        "entry": Rule("22.4.1", "A sensor whose region holds the viewer at load reports the "
                      "viewer's pose in the first tick.", "reading"),
        "quiet": Rule("22.4.1", "A viewer that does not move sends no position_changed."),
    }
    solo = True
    navigation = True
    ticks = 24
    clocks = [(8, 0.0), (16, 0.0)]

    def configure(self, rng: random.Random) -> None:
        pick = rng.random()
        if pick < 0.6:
            types = ["FLY", "ANY"] if rng.random() < 0.5 else ["FLY"]
        elif pick < 0.7:
            types = ["fly", "FLY"]                         # case sensitive: "fly" is unknown
        elif pick < 0.82:
            types = ["NONE", rng.choice(["FLY", "EXAMINE", "ANY"])]
        else:
            types = [rng.choice(["EXAMINE", "WALK", "LOOKAT", "ANY", "EXPLORE", "HOVER_x"]),
                     "FLY"]
        self.types = types
        self.speed = rng.choice([0.0, 0.5, 1.0, 1.0, 2.0, 4.0])
        self.scale = rng.choice([1.0, 1.0, 0.5, 2.0])
        self.translation = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        self.rotation = rng.choice([(0.0, 1.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.75),
                                    (0.0, 1.0, 0.0, -2.0), (1.0, 0.0, 0.0, 0.5),
                                    (0.6, 0.0, 0.8, 1.0)])
        self.position = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        yaw = rng.choice([0.0, 0.5, -1.5, 3.0])
        pitch = rng.choice([0.0, 0.0, 0.3, -0.4])
        self.orientation = rotation_of(xm.quat_mul(xm.quat((0.0, 1.0, 0.0, yaw)),
                                                   xm.quat((1.0, 0.0, 0.0, pitch))))
        # Hold one axis at a time, from tick 2 on, never two moves at once.
        k = 2
        self.holds = []
        while k < self.clock.ticks - 2:
            k += rng.randint(0, 3)
            length = rng.randint(1, 5)
            end = min(k + length, self.clock.ticks - 1)
            if end <= k:
                break
            if rng.random() < 0.6:
                axis = rng.randrange(3)
                sign = rng.choice([1.0, -1.0])
                move = [0.0, 0.0, 0.0]
                move[axis] = sign
                self.sends.append(act(k, "nav-move " + " ".join(xm.fmt32(c) for c in move)))
                self.sends.append(act(end, "nav-move 0 0 0"))
            else:
                key = rng.randint(1, 4)
                self.sends.append(act(k, f"nav-key {key} down"))
                self.sends.append(act(end, f"nav-key {key} up"))
            k = end + 1

    def xml(self, name: str) -> str:
        types = " ".join(f'"{s}"' for s in self.types)
        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type=\'{types}\' '
                f'speed="{xm.fmt32(self.speed)}" transitionType=\'"TELEPORT"\'/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.translation)}" '
                f'rotation="{encode("SFRotation", self.rotation)}" '
                f'scale="{encode("SFVec3f", (self.scale,) * 3)}">'
                f'<Viewpoint DEF="{name}_V" position="{encode("SFVec3f", self.position)}" '
                f'orientation="{encode("SFRotation", self.orientation)}"/></Transform>'
                f'<ProximitySensor DEF="{name}_P" size="100000 100000 100000"/></Group>')

    # ---- the viewer in the world

    def world_orientation(self):
        return xm.quat_mul(xm.quat(self.rotation), xm.quat(self.orientation))

    def world_position(self):
        return xm.add(self.translation,
                      xm.rotate(xm.quat(self.rotation), xm.scale(self.position, self.scale)))

    def direction(self, move: tuple) -> tuple:
        """The world direction of a held move (forward, right, up)."""
        view = self.world_orientation()
        forward = xm.rotate(view, (0.0, 0.0, -1.0))
        right = xm.rotate(view, (1.0, 0.0, 0.0))
        up = xm.rotate(xm.quat(self.rotation), (0.0, 1.0, 0.0))
        f, r, u = move
        return tuple(f * a + r * b + u * c for a, b, c in zip(forward, right, up))

    def held_moves(self, sends) -> dict[int, tuple]:
        """The move held at each tick, from the actions."""
        keys = {1: (1.0, 0.0, 0.0), 2: (-1.0, 0.0, 0.0), 3: (0.0, -1.0, 0.0), 4: (0.0, 1.0, 0.0)}
        move, down = (0.0, 0.0, 0.0), {}
        by_tick: dict[int, list] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s.value.split())
        held = {}
        for k in range(self.clock.ticks):
            for words in by_tick.get(k, []):
                if words[0] == "nav-move":
                    move = tuple(float(w) for w in words[1:4])
                else:
                    if words[2] == "down":
                        down[int(words[1])] = True
                    else:
                        down.pop(int(words[1]), None)
            total = list(move)
            for key in down:
                total = [a + b for a, b in zip(total, keys[key])]
            held[k] = tuple(total)
        return held

    def predict(self, sends) -> Prediction:
        p = Prediction()
        mode = first_type(self.types)
        pos = self.world_position()
        view = self.world_orientation()
        dt = 1.0 / self.clock.fps
        scale = max(16.0, max(abs(c) for c in pos) + 8.0)
        p.emit(0, "P.position_changed", exact(pos, scale=scale), "entry")
        p.emit(0, "P.orientation_changed", exact(rotation_of(view)), "entry")
        lost = False
        for k, move in self.held_moves(sends).items():
            if k == 0:
                continue
            if lost:
                p.emit(k, "P.position_changed", ANY, "type-open", OPEN)
                p.emit(k, "P.orientation_changed", ANY, "type-open", OPEN)
                continue
            if not any(move):
                p.emit(k, "P.position_changed", ANY, "quiet", NEVER)
                continue
            if mode == "NONE":
                p.emit(k, "P.position_changed", ANY, "none", NEVER)
                continue
            if mode != "FLY":
                lost = True                     # the view is no longer known
            if lost:
                p.emit(k, "P.position_changed", ANY, "type-open", OPEN)
                p.emit(k, "P.orientation_changed", ANY, "type-open", OPEN)
                continue
            if self.speed == 0.0:
                p.emit(k, "P.position_changed", ANY, "still", NEVER)
                continue
            step = xm.scale(self.direction(move), self.speed * self.scale * dt)
            pos = xm.add(pos, step)
            p.note("fly-axes")
            p.note("held")
            # 22.4.1: the sensor sends the new position in the timestamp it changes.
            p.emit(k, "P.position_changed", exact(pos, scale=scale), "speed")
            p.emit(k, "P.orientation_changed", ANY, "turn", NEVER)
        return p


class CollisionEvents(Model):
    """Collision isActive and collideTime as FLY carries the avatar into a box."""

    node = "Collision"
    root = "Group"
    parts = {"N": "NavigationInfo", "T": "Transform", "V": "Viewpoint", "C": "Collision",
             "D": "Collision"}
    outputs = {"C.isActive": "SFBool", "C.collideTime": "SFTime",
               "D.isActive": "SFBool", "D.collideTime": "SFTime"}
    covers = ("C.enabled", "C.proxy", "C.isActive", "C.collideTime", "N.avatarSize")
    rules = {
        "contact": Rule("23.4.2", "When the avatar comes within avatarSize[0] of an enabled "
                        "Collision's geometry, the Collision sends isActive TRUE and "
                        "collideTime."),
        "sampled": Rule("23.4.2", "collideTime is the timestamp of the tick whose move makes "
                        "contact.", "reading"),
        "radius": Rule("23.4.4", "avatarSize[0] and speed are scaled by the bound viewpoint's "
                       "transformation hierarchy; translation and rotation leave them alone."),
        "nested": Rule("23.4.2", "A Collision inside a Collision that both detect the "
                       "collision both send collideTime at the same time."),
        "load": Rule("23.4.2", "A collideTime is sent if the avatar is colliding with the "
                     "Collision's geometry when the Collision is read."),
        "load-active": Rule("23.4.2", "A Collision colliding when read also sends isActive "
                            "TRUE in that timestamp.", "reading"),
        "disabled": Rule("23.4.2", "enabled FALSE turns collision off for the Collision's "
                         "subtree, enabled Collision nodes inside it included."),
        "proxy": Rule("23.4.2", "With a proxy, only the proxy collides, not the children."),
        "blocked": Rule("23.4.2", "The avatar does not enter geometry, so a Collision behind "
                        "a box outside any Collision is never reached."),
        "miss": Rule("23.4.2", "Geometry the avatar never comes within avatarSize[0] of sends "
                     "nothing."),
        "pressing": Rule("23.4.2", "While the avatar keeps moving into the geometry it "
                         "touches, no second isActive TRUE is sent.", "reading"),
        "resting": Rule("23.4.2", "Whether an avatar resting against geometry still collides "
                        "is not stated.", "open"),
    }
    solo = True
    navigation = True
    ticks = 24
    clocks = [(8, 0.0), (16, 0.0)]
    HOLD_FROM = 2

    def configure(self, rng: random.Random) -> None:
        self.variant = rng.choice(["hit", "hit", "nested", "load", "disabled", "nested-off",
                                   "proxy-hit", "proxy-miss", "blocked", "miss"])
        self.speed = rng.choice([1.0, 2.0, 4.0])
        self.radius = rng.choice([0.25, 0.5, 1.0])
        self.scale = rng.choice([1.0, 1.0, 0.5, 2.0])
        self.box_scale = rng.choice([1.0, 0.5, 2.0])
        self.translation = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        self.yaw = rng.choice([0.0, 0.75, -2.0, 3.0])
        self.position = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        step = self.speed * self.scale / self.clock.fps
        r = self.radius * self.scale
        # The box's half sizes, in world units: tall and wide enough that any
        # avatar shape meets its front face first.
        self.half = (rng.choice([2.0, 3.0]) * r + 0.5 * self.scale,
                     4.0 * self.scale, rng.choice([0.25, 1.0]) * self.scale)
        # The near face's distance ahead: inside the radius at load, or so the
        # m-th held step makes contact, at least 0.15 of a step from the edge.
        if self.variant == "load":
            self.face = r * rng.uniform(0.2, 0.8)
        else:
            m = rng.randint(1, 8)
            self.face = r + (m - 1 + rng.uniform(0.15, 0.85)) * step
        self.lateral = 0.0
        if self.variant == "miss":
            self.lateral = rng.choice([1.0, -1.0]) * (self.half[0] + r + 0.5 * self.scale
                                                      + rng.uniform(0.0, 1.0))
        far = 20.0 * (self.half[0] + r + self.scale)
        self.far = far
        if self.variant == "blocked":
            # A plain box closer than C's, contact one to three steps earlier.
            self.plain_face = self.face - rng.randint(1, 3) * step
            if self.plain_face <= r:
                self.plain_face = self.face - step
            self.plain_face = max(self.plain_face, r + 0.15 * step)
        self.release = self.HOLD_FROM + 8 + rng.randint(0, 6)
        self.sends.append(act(self.HOLD_FROM, "nav-move 1 0 0"))
        self.sends.append(act(self.release, "nav-move 0 0 0"))

    # ---- the scene, laid out in the path frame: the eye, forward, right, up

    def eye(self):
        q = xm.quat((0.0, 1.0, 0.0, self.yaw))
        return xm.add(self.translation, xm.rotate(q, xm.scale(self.position, self.scale)))

    def place(self, forward: float, right: float) -> tuple:
        """The world point `forward` ahead and `right` to the right of the eye."""
        q = xm.quat((0.0, 1.0, 0.0, self.yaw))
        return xm.add(self.eye(), xm.rotate(q, (right, 0.0, -forward)))

    def box(self, face: float, right: float, depth: float | None = None) -> str:
        """A Transform holding a box whose near face is `face` ahead of the eye."""
        hx, hy, hz = self.half
        if depth is not None:
            hz = depth
        b = self.box_scale
        centre = self.place(face + hz, right)
        size = encode("SFVec3f", (2 * hx / b, 2 * hy / b, 2 * hz / b))
        return (f'<Transform translation="{encode("SFVec3f", centre)}" '
                f'rotation="{encode("SFRotation", (0.0, 1.0, 0.0, self.yaw))}" '
                f'scale="{encode("SFVec3f", (b,) * 3)}"><Shape><Box size="{size}"/></Shape>'
                f'</Transform>')

    def xml(self, name: str) -> str:
        v = self.variant
        aside = self.box(1.0, self.far)
        on_path = self.box(self.face, self.lateral)
        c_enabled = "false" if v in ("disabled", "nested-off") else "true"
        if v in ("nested", "nested-off"):
            inner = f'<Collision DEF="{name}_D">{on_path}</Collision>'
            c = f'<Collision DEF="{name}_C" enabled="{c_enabled}">{inner}</Collision>'
            d = ""
        elif v == "proxy-hit":
            c = (f'<Collision DEF="{name}_C">{aside}'
                 f'<Group containerField="proxy">{on_path}</Group></Collision>')
            d = f'<Collision DEF="{name}_D">{self.box(1.0, -self.far)}</Collision>'
        elif v == "proxy-miss":
            c = (f'<Collision DEF="{name}_C">{on_path}'
                 f'<Group containerField="proxy">{aside}</Group></Collision>')
            d = f'<Collision DEF="{name}_D">{self.box(1.0, -self.far)}</Collision>'
        else:
            c = f'<Collision DEF="{name}_C" enabled="{c_enabled}">{on_path}</Collision>'
            d = f'<Collision DEF="{name}_D">{aside}</Collision>'
        plain = ""
        if v == "blocked":
            gap = self.face - self.plain_face
            plain = self.box(self.plain_face, 0.0, depth=max(gap * 0.4, 1e-3))
        size = (f'{xm.fmt32(self.radius)} 1.6 0.75')
        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type=\'"FLY"\' '
                f'speed="{xm.fmt32(self.speed)}" avatarSize="{size}" '
                f'transitionType=\'"TELEPORT"\'/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.translation)}" '
                f'rotation="{encode("SFRotation", (0.0, 1.0, 0.0, self.yaw))}" '
                f'scale="{encode("SFVec3f", (self.scale,) * 3)}">'
                f'<Viewpoint DEF="{name}_V" position="{encode("SFVec3f", self.position)}"/>'
                f'</Transform>{c}{d}{plain}</Group>')

    def contact_tick(self) -> int:
        """The tick whose move first brings the avatar within its radius of the
        box ahead (0 when it starts there): travel and radius both scale with
        the viewpoint's hierarchy (23.4.4)."""
        step = self.speed * self.scale / self.clock.fps
        r = self.radius * self.scale
        k, gap = 0, self.face
        while gap >= r:
            k = self.HOLD_FROM if k == 0 else k + 1
            gap -= step
        return k

    def predict(self, sends) -> Prediction:
        p = Prediction()
        v = self.variant
        hits = {"hit": ("C",), "nested": ("C", "D"), "load": ("C",),
                "proxy-hit": ("C",)}.get(v, ())
        quiet = {"disabled": "disabled", "nested-off": "disabled", "proxy-miss": "proxy",
                 "blocked": "blocked", "miss": "miss"}.get(v, "miss")
        contact = self.contact_tick()
        for k in range(self.clock.ticks):
            for part in ("C", "D"):
                if part not in hits:
                    p.emit(k, f"{part}.isActive", ANY, quiet if part == "C" else "miss", NEVER)
                    p.emit(k, f"{part}.collideTime", ANY, quiet if part == "C" else "miss",
                           NEVER)
                    continue
                if k < contact:
                    p.emit(k, f"{part}.isActive", ANY, "miss", NEVER)
                    p.emit(k, f"{part}.collideTime", ANY, "miss", NEVER)
                elif k == contact:
                    why = "load" if v == "load" else ("nested" if v == "nested" else "contact")
                    if v != "load":
                        p.note("radius")
                    p.emit(k, f"{part}.isActive", exact(True),
                           "load-active" if v == "load" else "contact")
                    if v != "load":
                        p.note("sampled")
                        p.note("radius")
                    p.emit(k, f"{part}.collideTime", exact(self.clock.time(k)), why)
                elif k < self.release:
                    p.emit(k, f"{part}.isActive", ANY, "pressing", NEVER)
                    p.emit(k, f"{part}.collideTime", ANY, "resting", OPEN)
                else:
                    p.emit(k, f"{part}.isActive", ANY, "resting", OPEN)
                    p.emit(k, f"{part}.collideTime", ANY, "resting", OPEN)
        return p


TRANSITIONS = ("TELEPORT", "LINEAR", "ANIMATE")


def transition_of(types: list[str]) -> str:
    """The first transition type the clause names, else LINEAR (23.4.4)."""
    return next((t for t in types if t in TRANSITIONS), "LINEAR")


class ViewpointTransition(Model):
    """The viewer's path when a second Viewpoint is bound, under transitionType."""

    node = "Viewpoint"
    root = "Group"
    parts = {"N": "NavigationInfo", "A": "Viewpoint", "T": "Transform", "B": "Viewpoint",
             "P": "ProximitySensor", "Q": "ProximitySensor"}
    outputs = {"P.position_changed": "SFVec3f", "P.orientation_changed": "SFRotation",
               "N.transitionComplete": "SFBool", "Q.isActive": "SFBool", "Q.enterTime": "SFTime"}
    covers = ("B.jump", "N.transitionType", "N.transitionTime")
    rules = {
        "teleport": Rule("23.4.4", "Under TELEPORT the view moves to the new viewpoint at "
                         "once, with no position in between."),
        "linear": Rule("23.4.4", "Under LINEAR the position moves along the straight line to "
                       "the new viewpoint, in proportion to the time since the bind over "
                       "transitionTime."),
        "linear-turn": Rule("23.4.4", "Under LINEAR the orientation turns along the shortest "
                            "arc, in proportion to the time.", "reading"),
        "linear-zero": Rule("23.4.4", "A LINEAR transition of zero seconds is a teleport.",
                            "reading"),
        "first-type": Rule("23.4.4", "transitionType is an ordered list: the first type "
                           "recognized applies, and LINEAR when none is."),
        "complete": Rule("23.4.4", "transitionComplete is sent when the transition ends, at "
                         "the bind under TELEPORT, not before."),
        "complete-true": Rule("23.4.4", "transitionComplete carries TRUE.", "reading"),
        "sampled": Rule("23.4.4", "A LINEAR transition ends at the first tick at or after "
                        "transitionTime from the bind, with the view at the new viewpoint.",
                        "reading"),
        "jump-enter": Rule("23.3.1", "A jump into a ProximitySensor sends enterTime with the "
                           "bind's timestamp."),
        "no-jump": Rule("23.3.1", "With jump FALSE the view stays where it was."),
        "animate": Rule("23.4.4", "ANIMATE is a browser-specific effect.", "open"),
        "entry": Rule("22.4.1", "A sensor whose region holds the viewer at load reports the "
                      "viewer's pose in the first tick.", "reading"),
        "quiet": Rule("22.4.1", "A viewer that does not move sends no position_changed, and "
                      "one that does not turn no orientation_changed."),
        "load": Rule("23.4.4", "Whether binding the first viewpoint at load is a transition "
                     "that completes is not stated.", "open"),
        "path": Rule("22.4.1", "When a sensor's region is entered between samples of a "
                     "transition is not stated.", "open"),
    }
    solo = True         # one viewer per scene
    ticks = 24
    clocks = [(8, 0.0), (16, 0.0)]

    def configure(self, rng: random.Random) -> None:
        self.types = rng.choice([["TELEPORT"], ["LINEAR"], ["LINEAR"], ["ANIMATE"], [],
                                 ["SLIDE_x"], ["SLIDE_x", "TELEPORT"], ["LINEAR", "TELEPORT"],
                                 ["teleport", "LINEAR"]])
        self.duration = rng.choice([0.0, 0.25, 0.5, 1.0, 1.0])
        self.jump = rng.random() < 0.8
        self.a_pos = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        self.a_yaw = rng.choice([0.0, 0.5, -1.0])
        self.t_pos = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        self.t_yaw = rng.choice([0.0, 0.0, 0.75, -2.0])
        self.b_pos = tuple(float(rng.randint(-8, 8)) / 2 for _ in range(3))
        if rng.random() < 0.5:
            self.b_yaw = self.a_yaw - self.t_yaw         # the same world orientation
        else:
            self.b_yaw = rng.choice([0.0, 1.0, -0.5, 2.5])
        if xm.norm(xm.sub(self.b_world(), self.a_pos)) < 3.0:
            self.b_pos = xm.add(self.b_pos, (0.0, 0.0, 8.0))
        self.bind = rng.randint(2, 6)
        self.sends.append(Send(self.bind, "B.set_bind", "SFBool", "true"))

    def b_world(self) -> tuple:
        return xm.add(self.t_pos, xm.rotate(xm.quat((0.0, 1.0, 0.0, self.t_yaw)), self.b_pos))

    def xml(self, name: str) -> str:
        types = " ".join(f'"{t}"' for t in self.types)
        jump = "true" if self.jump else "false"
        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type=\'"EXAMINE" "ANY"\' '
                f'transitionType=\'{types}\' transitionTime="{xm.fmt32(self.duration)}"/>'
                f'<Viewpoint DEF="{name}_A" position="{encode("SFVec3f", self.a_pos)}" '
                f'orientation="0 1 0 {xm.fmt32(self.a_yaw)}"/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.t_pos)}" '
                f'rotation="0 1 0 {xm.fmt32(self.t_yaw)}">'
                f'<Viewpoint DEF="{name}_B" jump="{jump}" '
                f'position="{encode("SFVec3f", self.b_pos)}" '
                f'orientation="0 1 0 {xm.fmt32(self.b_yaw)}"/></Transform>'
                f'<ProximitySensor DEF="{name}_P" size="100000 100000 100000"/>'
                f'<ProximitySensor DEF="{name}_Q" center="{encode("SFVec3f", self.b_world())}" '
                f'size="2 2 2"/></Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        a_q = xm.quat((0.0, 1.0, 0.0, self.a_yaw))
        b_q = xm.quat_mul(xm.quat((0.0, 1.0, 0.0, self.t_yaw)), xm.quat((0.0, 1.0, 0.0, self.b_yaw)))
        a, b = self.a_pos, self.b_world()
        turns = abs(abs(sum(x * y for x, y in zip(a_q, b_q))) - 1.0) > 1e-9
        scale = 16.0
        mode = transition_of(self.types)
        if mode == "LINEAR" and self.duration == 0.0:
            mode = "TELEPORT0"
        bind = next((s.tick for s in sends if s.field == "B.set_bind"), self.clock.ticks)
        tb = self.clock.time(bind)
        end = bind + round(self.duration * self.clock.fps)
        p.emit(0, "P.position_changed", exact(a, scale=scale), "entry")
        p.emit(0, "P.orientation_changed", exact(rotation_of(a_q)), "entry")
        p.emit(0, "N.transitionComplete", ANY, "load", OPEN)
        for k in range(1, self.clock.ticks):
            if k < bind:
                for f in ("P.position_changed", "P.orientation_changed", "N.transitionComplete"):
                    p.emit(k, f, ANY, "quiet" if f.startswith("P") else "complete", NEVER)
                continue
            if not self.jump:
                p.emit(k, "P.position_changed", ANY, "no-jump", NEVER)
                p.emit(k, "P.orientation_changed", ANY, "no-jump", NEVER)
                p.emit(k, "Q.isActive", ANY, "no-jump", NEVER)
                p.emit(k, "N.transitionComplete", ANY, "load", OPEN)
                continue
            if mode == "ANIMATE":
                for f in self.outputs:
                    p.emit(k, f, ANY, "animate", OPEN)
                continue
            if mode in ("TELEPORT", "TELEPORT0"):
                rule = "teleport" if mode == "TELEPORT" else "linear-zero"
                if k == bind:
                    if self.types and self.types[0] != "TELEPORT" and mode == "TELEPORT":
                        p.note("first-type")
                    p.emit(k, "P.position_changed", exact(b, scale=scale), rule)
                    if turns:
                        p.emit(k, "P.orientation_changed", exact(rotation_of(b_q)), rule)
                    else:
                        p.emit(k, "P.orientation_changed", ANY, "quiet", NEVER)
                    p.note("complete-true")
                    p.emit(k, "N.transitionComplete", exact(True), "complete")
                    p.emit(k, "Q.isActive", exact(True), "jump-enter")
                    p.emit(k, "Q.enterTime", exact(tb), "jump-enter")
                else:
                    for f in ("P.position_changed", "P.orientation_changed",
                              "N.transitionComplete"):
                        p.emit(k, f, ANY, "quiet" if f.startswith("P") else "complete", NEVER)
                continue
            # LINEAR over the duration.
            first = not self.types or self.types[0] != "LINEAR"
            for f in ("Q.isActive", "Q.enterTime"):
                p.emit(k, f, ANY, "path", OPEN)
            if k > end:
                for f in ("P.position_changed", "P.orientation_changed",
                          "N.transitionComplete"):
                    p.emit(k, f, ANY, "quiet" if f.startswith("P") else "complete", NEVER)
                continue
            s = (self.clock.time(k) - tb) / self.duration
            pos = xm.lerp(a, b, s)
            q = xm.quat_slerp(a_q, b_q, s)
            if k == bind:
                p.emit(k, "P.position_changed", exact(a, scale=scale), "linear", MAY)
                p.emit(k, "P.orientation_changed", exact(rotation_of(a_q)), "linear-turn", MAY)
                p.emit(k, "N.transitionComplete", ANY, "complete", NEVER)
                continue
            if first:
                p.note("first-type")
            if k == end:
                p.note("sampled")
            p.emit(k, "P.position_changed", exact(pos, scale=scale), "linear")
            if turns:
                p.emit(k, "P.orientation_changed", exact(rotation_of(q)), "linear-turn")
            else:
                p.emit(k, "P.orientation_changed", ANY, "quiet", NEVER)
            if k == end:
                p.note("sampled")
                p.note("complete-true")
                p.emit(k, "N.transitionComplete", exact(True), "complete")
            else:
                p.emit(k, "N.transitionComplete", ANY, "complete", NEVER)
        return p


def rotation_of(q) -> tuple:
    """An SFRotation for a unit quaternion (w, x, y, z)."""
    w, x, y, z = q
    w = max(-1.0, min(1.0, w))
    s = math.sqrt(max(0.0, 1.0 - w * w))
    if s < 1e-9:
        return (0.0, 0.0, 1.0, 0.0)
    return (x / s, y / s, z / s, 2 * math.acos(w))


class WalkTerrain(Model):
    """Observe the WALK avatar above a level floor and a box step."""

    node = "NavigationInfo"
    root = "Group"
    parts = {"N": "NavigationInfo", "P": "ProximitySensor"}
    stored = {"P.position_changed": "SFVec3f"}
    covers = ("N.avatarSize",)
    rules = {
        "floor": Rule("23.2.4", "Terrain following maintains the avatar height above the floor."),
        "step": Rule("23.2.4", "A step below the maximum step height can be climbed."),
        "wall": Rule("23.2.4", "An obstacle above the maximum step height blocks forward travel."),
    }
    solo = True
    navigation = True
    clocks = [(16, 0.0)]
    ticks = 76

    def configure(self, rng: random.Random) -> None:
        self.ground = rng.choice((-0.5, 0.0, 0.5))
        self.height = rng.choice((1.5, 1.75))
        self.radius = rng.choice((0.25, 0.375))
        self.step = rng.choice((0.25, 0.5, 1.25, 2.0))
        self.sends.extend([act(33, "nav-move 1 0 0"), act(73, "nav-move 0 0 0")])

    def xml(self, name: str) -> str:
        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type="&quot;WALK&quot;" '
                f'speed="2" avatarSize="{self.radius} {self.height} 0.75"/>'
                f'<Viewpoint position="0 {self.ground + 3} 5"/>'
                f'<ProximitySensor DEF="{name}_P" size="100 100 100"/>'
                f'<Transform translation="0 {self.ground - 0.5} 0">'
                '<Shape><Box size="100 1 100"/></Shape></Transform>'
                f'<Transform translation="0 {self.ground + self.step / 2} 0">'
                f'<Shape><Box size="4 {self.step} 2"/></Shape></Transform></Group>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        eye = self.ground + self.height
        p.store(32, "P.position_changed", exact((0.0, eye, 5.0), atol=0.002), "floor")
        if len(sends) != 2:
            return p
        if self.step < 0.75:
            # The final sample is over the middle of the step, after 2.5 s of travel.
            p.store(74, "P.position_changed",
                    exact((0.0, eye + self.step, 0.0), atol=(0.002, 0.002, 0.15)), "step")
        else:
            p.store(74, "P.position_changed",
                    exact((0.0, eye, 1.0 + self.radius), atol=0.002), "wall")
        return p


def turn_to(direction) -> tuple:
    """The shortest turn from the local -Z axis to a unit direction, as a quaternion."""
    x, y, z = direction
    if z > 1 - 1e-9:
        return (0.0, 0.0, 1.0, 0.0)
    return xm.normalize((1.0 - z, y, -x, 0.0))


def carried_on(eye, start, s: float, position, orientation) -> tuple:
    """The pose that a motion at an even pace from (eye, start) reaches at its end, given
    its pose a fraction s of the way."""
    turned = xm.quat_mul(xm.quat_conj(start), xm.quat(orientation))
    x, y, z, angle = rotation_of(turned if turned[0] >= 0 else xm.scale(turned, -1.0))
    return (xm.add(eye, xm.scale(xm.sub(position, eye), 1 / s)),
            xm.quat_mul(start, xm.quat((x, y, z, angle / s))))


SEEN = ("P.position_changed", "SFVec3f")


@dataclass(frozen=True)
class Aims:
    """An orientation, read beside the position it was sent with, a fraction s of the way to
    a view (the local -Z axis) that passes through `center`. The roll about it is not stated."""

    center: tuple
    eye: tuple
    start: tuple
    s: float

    def __call__(self, position, orientation) -> Want:
        end, q = carried_on(self.eye, self.start, self.s, position, orientation)
        to = xm.normalize(xm.sub(self.center, end))
        if xm.norm(xm.sub(xm.rotate(q, (0.0, 0.0, -1.0)), to)) <= 1e-3:
            return exact(orientation)
        return exact(rotation_of(xm.quat_slerp(self.start, turn_to(to), self.s)))


@dataclass(frozen=True)
class StandsOff:
    """A position a fraction s of the way to one outside the sphere about the object, and
    near enough to see it well."""

    center: tuple
    radius: float
    eye: tuple
    s: float

    def __call__(self, position) -> Want:
        end = xm.add(self.eye, xm.scale(xm.sub(position, self.eye), 1 / self.s))
        away = xm.sub(end, self.center)
        d = xm.norm(away)
        if self.radius <= d <= 20 * self.radius:
            return exact(position)
        side = xm.scale(away, 1 / d) if d else (0.0, 0.0, 1.0)
        return exact(xm.lerp(self.eye, xm.add(self.center, xm.scale(side, 3 * self.radius)),
                             self.s))


class LookatNavigation(Model):
    """A click on one of two boxes under LOOKAT, seen from a Viewpoint in a moved frame."""

    node = "NavigationInfo"
    root = "Group"
    parts = {"N": "NavigationInfo", "T": "Transform", "V": "Viewpoint", "P": "ProximitySensor"}
    outputs = {"P.position_changed": "SFVec3f", "P.orientation_changed": "SFRotation",
               "N.transitionComplete": "SFBool"}
    stored = {"V.centerOfRotation": "SFVec3f"}
    covers = ("N.type", "N.transitionType", "N.transitionTime", "N.transitionComplete",
              "V.centerOfRotation")
    rules = {
        "aim": Rule("23.4.4", "LOOKAT ends with the view aimed at the centre of the selected "
                    "object's bounding box."),
        "distance": Rule("23.4.4", "The view ends at a convenient distance: clear of the object, "
                         "and within twenty of its radii.", "reading"),
        "pivot": Rule("23.4.4", "LOOKAT sets the bound Viewpoint's centerOfRotation to the "
                      "object's approximate centre, in the Viewpoint's coordinates."),
        "keep-pivot": Rule("23.4.4", "Until an object is selected centerOfRotation keeps its value."),
        "teleport": Rule("23.4.4", "Under TELEPORT the view is there at once and "
                         "transitionComplete is sent in the same tick."),
        "duration": Rule("23.4.4", "Under LINEAR the transition lasts transitionTime, and "
                         "transitionComplete is sent when it ends and not before."),
        "linear": Rule("23.4.4", "Under LINEAR the position and orientation change at an even "
                       "pace, so a pose on the way tells the end it leads to, and that end "
                       "stands clear of the object and faces its centre.", "reading"),
        "press": Rule("23.4.4", "What is sent in the tick of the click, before any time has "
                      "passed, is not stated.", "open"),
        "miss": Rule("23.4.4", "A click that selects no object moves nothing."),
        "still": Rule("22.4.1", "A viewer that does not move sends no position_changed, "
                      "orientation_changed or transitionComplete."),
        "entry": Rule("22.4.1", "The first tick reports the viewer's pose; whether binding at "
                      "load completes a transition is not stated.", "open"),
    }
    solo = True
    navigation = True
    ticks = 24
    clocks = [(8, 0.0), (16, 0.0)]

    def configure(self, rng: random.Random) -> None:
        self.types = rng.choice((["LOOKAT"], ["LOOKAT", "EXAMINE"], ["none", "LOOKAT", "ANY"]))
        self.transition = rng.choice(("TELEPORT", "LINEAR", "LINEAR"))
        self.steps = rng.choice((2, 4, 8))
        self.shift = tuple(float(rng.randint(-4, 4)) for _ in range(3))
        self.turn = rng.choice((0.0, 0.5, -1.0, 2.0))
        # The Viewpoint's own place and turn, within that frame.
        self.place = tuple(float(rng.randint(-3, 3)) for _ in range(3))
        self.face = rng.choice((0.0, 0.75, -1.5))
        self.eye = xm.add(self.shift, xm.rotate(xm.quat((0.0, 1.0, 0.0, self.turn)), self.place))
        # Two boxes in different directions from the viewer, never in line with it.
        self.boxes = []
        for side in (-1, 1):
            at = (side * float(rng.randint(8, 14)), float(rng.randint(-5, 5)),
                  float(rng.randint(-14, 14)))
            size = tuple(rng.choice((1.0, 2.0, 4.0)) for _ in range(3))
            self.boxes.append((xm.add(self.eye, at), size))
        self.picked = rng.randrange(2)
        self.press = rng.randint(6, 9)

        def click(tick: int, toward) -> None:
            ray = (*self.eye, *toward)
            self.sends += [act(tick, "pointer " + " ".join(xm.fmt32(c) for c in ray)),
                           act(tick, "button down"), act(tick + 1, "button up")]

        click(2, (0.0, 1.0, 0.0))
        click(self.press, xm.sub(self.boxes[self.picked][0], self.eye))

    def xml(self, name: str) -> str:
        shapes = "".join(f'<Transform translation="{encode("SFVec3f", at)}"><Shape><Box size='
                         f'"{encode("SFVec3f", size)}"/></Shape></Transform>'
                         for at, size in self.boxes)
        types = " ".join(f'"{t}"' for t in self.types)
        return (f'<Group DEF="{name}"><NavigationInfo DEF="{name}_N" type=\'{types}\' '
                f'transitionType=\'"{self.transition}"\' '
                f'transitionTime="{encode("SFTime", self.steps / self.clock.fps)}"/>'
                f'<Transform DEF="{name}_T" translation="{encode("SFVec3f", self.shift)}" '
                f'rotation="0 1 0 {xm.fmt32(self.turn)}">'
                f'<Viewpoint DEF="{name}_V" position="{encode("SFVec3f", self.place)}" '
                f'orientation="0 1 0 {xm.fmt32(self.face)}" centerOfRotation="1 2 3"/></Transform>'
                f'<ProximitySensor DEF="{name}_P" size="100000 100000 100000"/>{shapes}</Group>')

    def predict(self, sends) -> Prediction:
        p = Prediction()
        center, size = self.boxes[self.picked]
        clicked = [s.tick for s in sends if s.field == "button" and s.value == "button down"]
        press = self.press if self.press in clicked else self.clock.ticks
        end = press + (0 if self.transition == "TELEPORT" else self.steps)
        rule = "teleport" if self.transition == "TELEPORT" else "duration"
        pivot = xm.rotate(xm.quat_conj(xm.quat((0.0, 1.0, 0.0, self.turn))),
                          xm.sub(center, self.shift))
        start = xm.quat((0.0, 1.0, 0.0, self.turn + self.face))
        for k in range(self.clock.ticks):
            if k == 0:
                for f in self.outputs:
                    p.emit(k, f, ANY, "entry", OPEN)
            elif k == press < end:
                p.emit(k, "P.position_changed", ANY, "press", OPEN)
                p.emit(k, "P.orientation_changed", ANY, "press", OPEN)
                p.emit(k, "N.transitionComplete", ANY, rule, NEVER)
            elif press <= k <= end:
                s = (k - press) / (end - press) if k < end else 1.0
                place = Relative((SEEN,), StandsOff(center, xm.norm(size) / 2, self.eye, s))
                aim = Relative((SEEN, ("P.orientation_changed", "SFRotation")),
                               Aims(center, self.eye, start, s))
                p.emit(k, "P.position_changed", place, "distance" if k == end else "linear")
                p.emit(k, "P.orientation_changed", aim, "aim" if k == end else "linear")
                p.emit(k, "N.transitionComplete", exact(True) if k == end else ANY, rule,
                       MUST if k == end else NEVER)
            else:
                for f in self.outputs:
                    p.emit(k, f, ANY, "miss" if k in clicked else "still", NEVER)
            if k < press:
                p.store(k, "V.centerOfRotation", exact((1.0, 2.0, 3.0)), "keep-pivot")
            elif k >= end:
                p.store(k, "V.centerOfRotation", exact(pivot, scale=16.0), "pivot")
        return p


MODELS = [LodLevels, FlyNavigation, CollisionEvents, ViewpointTransition, WalkTerrain,
          LookatNavigation]
