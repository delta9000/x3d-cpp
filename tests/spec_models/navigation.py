"""Navigation component (ISO/IEC 19775-1 clause 23), read from the clause.

23.4.3 gives the LOD step function over the distance from the viewer, in the
LOD's own coordinate system, to its centre. A case is a Viewpoint at the
origin, so that the runner's viewer pose is the viewer's place in the world,
and an LOD inside a Transform that moves, turns and scales it.

23.4.4 gives the NavigationInfo type list, speed and its scaling by the bound
viewpoint's transformation. FlyNavigation drives the runner's SDK navigation
and reads the viewer's position from a ProximitySensor that encloses the
world (22.4.1).
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import ANY, MAY, NEVER, OPEN, Model, Prediction, Rule, act, encode, exact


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
                f'<LOD DEF="{name}_L" forceTransitions="true" '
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
        for s in sends:
            k = s.tick
            # Shrinking may drop a pose; the distance is the one drawn for its tick.
            index, why = self.level(self.dists[k])
            notes = [r for r in (why, "scale" if scaled else None) if r]
            if shown is None:
                for r in notes:
                    p.note(r)
                p.emit(k, "L.level_changed", exact(index), "first")
            elif index != shown:
                for r in notes:
                    p.note(r)
                p.emit(k, "L.level_changed", exact(index), "level")
            else:
                for r in notes:
                    p.note(r)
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


def rotation_of(q) -> tuple:
    """An SFRotation for a unit quaternion (w, x, y, z)."""
    w, x, y, z = q
    w = max(-1.0, min(1.0, w))
    s = math.sqrt(max(0.0, 1.0 - w * w))
    if s < 1e-9:
        return (0.0, 0.0, 1.0, 0.0)
    return (x / s, y / s, z / s, 2 * math.acos(w))


MODELS = [LodLevels, FlyNavigation]
