"""GeoLOD (ISO/IEC 19775-1 25.3.4): which tile is drawn, by range.

GeoLodTiles stands a viewer at a Viewpoint at the world origin, moves it by its head
pose, and draws a GeoLOD whose center is some metres to kilometres from its
GeoOrigin. The root tile is an authored Shape or a file beside the scene. Up to four
child tiles are files, one of which may be missing. A viewer on the range itself, a
GeoLOD without a GeoOrigin, both root fields and nested GeoLODs are not modelled."""

from __future__ import annotations

import random

from . import x3dmath as xm
from .envsensors import pose_text
from .framework import MAY, FrameCheck, Model, Prediction, Rule, act, encode, exact
from .geospatial import random_region, random_system
from .x3dmath import f32

CLAUSE = "25.3.4"
TILES = ("Root", "C1", "C2", "C3", "C4")


class GeoLodTiles(Model):
    node = "GeoLOD"
    root = "Group"
    parts = {"Lod": "GeoLOD", "VP": "Viewpoint"}
    outputs = {"Lod.level_changed": "SFInt32"}
    covers = ("Lod.center", "Lod.range", "Lod.geoSystem", "Lod.geoOrigin", "Lod.rootNode",
              "Lod.rootUrl", "Lod.child1Url", "Lod.child2Url", "Lod.child3Url", "Lod.child4Url",
              "Lod.children", "Lod.level_changed", "Lod.visible")
    rules = {
        "outside": Rule(CLAUSE, "While the viewer is farther than range metres from center only "
                        "the root tile is drawn, from rootNode or rootUrl."),
        "inside": Rule(CLAUSE, "Closer than range the tiles of all the given child URLs are drawn "
                       "in the root's place."),
        "incomplete": Rule(CLAUSE, "The children replace the root only when every given child URL "
                           "has loaded, so with a missing one the root stays."),
        "no-children": Rule(CLAUSE, "Without child URLs the root tile is drawn at any distance.",
                            "reading"),
        "level": Rule(CLAUSE, "level_changed sends 0 when the root tile is shown and 1 when the "
                      "children are, only when that changes."),
        "at-once": Rule(CLAUSE, "Files beside the scene are loaded, and their tiles drawn, in the "
                        "tick that finds the viewer inside range.", "reading"),
        "first-level": Rule(CLAUSE, "Whether the level at the start is sent is not stated; a sent "
                            "one has its value.", "reading"),
        "hidden": Rule("10.3.1", "visible FALSE draws no tile and leaves the levels as they are."),
    }
    ticks = 20
    feed_ticks = tuple(range(ticks))
    clocks = [(8, 0.0), (8, 3.0)]
    solo = True

    def configure(self, rng: random.Random) -> None:
        lat, lon = random_region(rng)
        height = rng.uniform(-50.0, 2000.0)
        origin = random_system(rng, lat, lon)
        self.origin = origin, tuple(float(xm.fmt64(c)) for c in origin.from_gd(lat, lon, height))
        self.system = random_system(rng, lat, lon)
        away = rng.choice((1e-5, 1e-3, 1e-2))
        center = self.system.from_gd(lat + rng.uniform(-away, away), lon + rng.uniform(-away, away),
                                     height + rng.uniform(-100.0, 100.0))
        self.center = tuple(float(xm.fmt64(c)) for c in center)
        self.place = xm.sub(self.system.to_gc(self.center), origin.to_gc(self.origin[1]))
        self.range = rng.choice((None, 25.0, 400.0, 5000.0))
        self.from_url = rng.random() < 0.5
        self.children = sorted(rng.sample(range(1, 5), rng.choice((0, 1, 2, 3, 4, 4))))
        self.missing = rng.choice(self.children) if self.children and rng.random() < 0.2 else None
        reach = self.range or 10.0
        # The start pose, then a move every few ticks, never close to the range itself.
        tick, self.poses = 0, []
        while tick < self.clock.ticks:
            direction = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
            distance = reach * rng.choice((0.0, 0.3, 0.9, 1.1, 1.8, 4.0))
            eye = tuple(f32(c) for c in xm.add(self.place, xm.scale(direction, distance)))
            self.poses.append((tick, eye))
            self.sends.append(act(tick, pose_text(eye, (0.0, 1.0, 0.0, rng.choice((0.0, 1.5))))))
            tick += rng.randint(2, 5)
        if rng.random() < 0.4:
            off = rng.randint(3, 12)
            self.sends += [act(off, "send {name}_Lod.visible false"),
                           act(off + rng.randint(1, 4), "send {name}_Lod.visible true")]

    @staticmethod
    def tile(name, part):
        return (f'<Transform translation="{TILES.index(part)} 0 0"><Shape DEF="{name}_{part}">'
                '<Appearance><Material/></Appearance><Box size="0.5 0.5 0.5"/></Shape></Transform>')

    def files(self, name):
        parts = [f"C{i}" for i in self.children if i != self.missing]
        return {f"{name}-{part}.x3d": (
            '<?xml version="1.0" encoding="UTF-8"?>\n<X3D profile="Interchange" version="4.0">'
            f'<Scene>{self.tile(name, part)}</Scene></X3D>\n')
            for part in (*parts, *(("Root",) if self.from_url else ()))}

    def xml(self, name):
        osys, coords = self.origin
        attrs = f' center="{encode("SFVec3d", self.center)}" geoSystem=\'{self.system.attribute()}\''
        if self.range is not None:
            attrs += f' range="{self.range}"'
        for i in self.children:
            attrs += f' child{i}Url=\'"{name}-C{i}.x3d"\''
        if self.from_url:
            attrs += f' rootUrl=\'"{name}-Root.x3d"\''
            root = ""
        else:
            root = self.tile(name, "Root").replace("<Transform", '<Transform containerField="rootNode"')
        return (f'<Group DEF="{name}"><Viewpoint DEF="{name}_VP" position="0 0 0"/>'
                f'<GeoLOD DEF="{name}_Lod"{attrs}><GeoOrigin containerField="geoOrigin" '
                f"geoSystem='{osys.attribute()}' geoCoords=\"{encode('SFVec3d', coords)}\"/>"
                f'{root}</GeoLOD></Group>')

    def predict(self, sends):
        p = Prediction()
        poses, seen = {}, {}
        for s in sends:
            words = s.value.split()
            if words[0] == "viewer":
                poses[s.tick] = tuple(map(float, words[1:4]))
            else:
                seen[s.tick] = words[-1] == "true"
        eye, visible, level = (0.0, 0.0, 0.0), True, None
        for tick in range(self.clock.ticks):
            eye, visible = poses.get(tick, eye), seen.get(tick, visible)
            distance = xm.norm(xm.sub(eye, self.place))
            near = distance < (10.0 if self.range is None else self.range)
            now = int(near and bool(self.children) and self.missing is None)
            if level is None:
                p.emit(tick, "Lod.level_changed", exact(now), "first-level", MAY)
            elif now != level:
                if now:
                    p.note("at-once")
                p.emit(tick, "Lod.level_changed", exact(now), "level")
            level = now
            if now:
                drawn, rule = {f"C{i}" for i in self.children}, "inside"
            else:
                drawn = {"Root"}
                rule = ("outside" if not near else "no-children" if not self.children
                        else "incomplete")
            if not visible:
                drawn, rule = set(), "hidden"
            p.frames[tick] = [FrameCheck(
                part, rule, f"{part} {'drawn' if part in drawn else 'not drawn'} at "
                f"{distance:.6g} m", lambda item, want=part in drawn: bool(item) == want)
                for part in TILES]
        return p


MODELS = [GeoLodTiles]
