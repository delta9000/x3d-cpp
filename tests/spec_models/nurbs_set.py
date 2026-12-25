"""How a NurbsSet tessellates its surfaces (ISO/IEC 19775-1 27.4.8).

Three flat patches with tessellations of their own stand in Shapes, and a NurbsSet names some
of them. The model counts the triangle corners of each patch while events put patches into the
set, take them out and change its scale. A fourth patch is named by the set alone.
"""

from __future__ import annotations

import random

from .framework import FrameCheck, Model, Prediction, Rule, Send, act

PATCHES = "ABC"


class NurbsSetTessellation(Model):
    """How many steps each patch is divided into."""

    node = "NurbsSet"
    root = "Group"
    parts = {"G": "NurbsSet", **dict.fromkeys(PATCHES, "NurbsPatchSurface")}
    covers = ("G.geometry", "G.addGeometry", "G.removeGeometry", "G.tessellationScale")
    ticks = 12
    clocks = [(8, 0.0), (16, 100.0)]
    feed_ticks = tuple(range(12))
    rules = {
        "own": Rule("27.4.9", "A patch outside the set has as many steps in each direction as its tessellation says."),
        "common": Rule("27.4.8", "The patches of a set are divided alike, by the finest division any of them asks "
                       "for, so that borders with the same control points meet.", "reading"),
        "scale": Rule("27.4.8", "tessellationScale scales the tessellation of the patches in the set."),
        "add": Rule("27.4.8", "addGeometry puts patches into the set; one that is there already is ignored."),
        "remove": Rule("27.4.8", "removeGeometry takes patches out; one that is not there is ignored."),
        "replace": Rule("4.4.2.2", "A new geometry list replaces the old one."),
        "not-drawn": Rule("27.4.8", "The set draws nothing: a patch that no Shape holds is not seen."),
    }
    VERBS = {"addGeometry": "add", "removeGeometry": "remove", "geometry": "replace"}

    def configure(self, rng: random.Random) -> None:
        self.steps = {x: (rng.randint(1, 9), rng.randint(1, 9)) for x in PATCHES}
        self.first = [x for x in PATCHES if rng.random() < 0.5]
        self.scale = rng.choice((1.0, 1.0, 2.0))
        for tick in sorted(rng.sample(range(1, self.ticks), 6)):
            if rng.random() < 0.25:
                self.sends.append(Send(tick, "G.tessellationScale", "SFFloat", rng.choice((1.0, 2.0, 3.0))))
                continue
            some = rng.sample(PATCHES, rng.randint(1, 2))
            self.sends.append(act(tick, f"send {{name}}_G.{rng.choice(list(self.VERBS))} "
                                  + " ".join("{name}_" + x for x in some)))

    def xml(self, name: str) -> str:
        def patch(label: str, u: int, v: int, place: str) -> str:
            return (f'<NurbsPatchSurface DEF="{name}_{label}" {place} uOrder="2" vOrder="2" uDimension="2" '
                    f'vDimension="2" uTessellation="{u}" vTessellation="{v}" uKnot="0 0 1 1" vKnot="0 0 1 1">'
                    '<Coordinate containerField="controlPoint" point="0 0 0 1 0 0 0 1 0 1 1 0"/></NurbsPatchSurface>')

        shapes = "".join(f'<Shape DEF="{name}_S{x}">{patch(x, *self.steps[x], "")}</Shape>' for x in PATCHES)
        members = "".join(f'<NurbsPatchSurface USE="{name}_{x}" containerField="geometry"/>' for x in self.first)
        lone = patch("Lone", 1, 1, 'containerField="geometry"')
        return (f'<Group DEF="{name}">{shapes}<NurbsSet DEF="{name}_G" tessellationScale="{self.scale}">'
                f"{members}{lone}</NurbsSet></Group>")

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        members, scale = set(self.first), self.scale
        why = dict.fromkeys(PATCHES, "")
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick):
                if s.field == "G.tessellationScale":
                    scale = s.value
                    why.update(dict.fromkeys(PATCHES, "scale"))
                    continue
                target, *names = s.value.split()[1:]
                verb, some = target.partition(".")[2], {x[-1] for x in names}
                members = (members | some if verb == "addGeometry" else members - some if verb == "removeGeometry"
                           else some)
                why.update(dict.fromkeys(PATCHES if verb == "geometry" else some, self.VERBS[verb]))
            finest = max((step for x in members for step in self.steps[x]), default=0)
            checks = p.frames[tick] = [FrameCheck("G", "not-drawn", "nothing", lambda item: not item),
                                       FrameCheck("Lone", "not-drawn", "nothing", lambda item: not item)]
            for x in PATCHES:
                u, v = (round(finest * scale),) * 2 if x in members else self.steps[x]
                rule = why[x] or ("common" if x in members else "own")
                checks.append(FrameCheck("S" + x, rule, f"{u} by {v} steps",
                                         lambda item, want=6 * u * v: item.get("vertices") == want))
        return p


MODELS = [NurbsSetTessellation]
