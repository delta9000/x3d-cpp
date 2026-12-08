"""Navigation component nodes that respond to the viewer (ISO/IEC 19775-1
clause 23), read from the clause.

23.4.3 gives the LOD step function over the distance from the viewer, in the
LOD's own coordinate system, to its centre. A case is a Viewpoint at the
origin, so that the runner's viewer pose is the viewer's place in the world,
and an LOD inside a Transform that moves, turns and scales it.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import ANY, NEVER, Model, Prediction, Rule, act, encode, exact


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


MODELS = [LodLevels]
