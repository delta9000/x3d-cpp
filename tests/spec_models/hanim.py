"""HAnim pose, displacements and motion from clauses 26 and ISO/IEC 19774."""

from __future__ import annotations

import math
from dataclasses import dataclass, replace

from . import x3dmath as xm
from .framework import MAY, FrameCheck, Model, Prediction, Rule, Send, encode, exact

ZERO = (0.0, 0.0, 0.0)
UNIT = (1.0, 1.0, 1.0)
FEED_TOLERANCE = 8e-6  # feed vectors are printed with six significant digits


def attributes(fields):
    return " ".join(f'{name}="{encode(ftype, value)}"' for name, ftype, value in fields)


@dataclass(frozen=True)
class Pose:
    translation: tuple = ZERO
    angle: float = 0.0
    center: tuple = ZERO
    scale: tuple = UNIT

    def point(self, point):
        offset = xm.sub(point, self.center)
        offset = tuple(x * s for x, s in zip(offset, self.scale))
        x, y, z = offset
        c, s = math.cos(self.angle), math.sin(self.angle)
        return xm.add(xm.add(self.translation, self.center), (x * c - y * s, x * s + y * c, z))

    def attrs(self):
        return attributes((
            ("translation", "SFVec3f", self.translation),
            ("rotation", "SFRotation", (0, 0, 1, self.angle)),
            ("center", "SFVec3f", self.center),
            ("scale", "SFVec3f", self.scale),
        ))


def displaced(points, offsets, weights):
    """Each selected point is offset from its base, summing the displacers."""
    result = list(points)
    for ((indices, vectors), weight) in zip(offsets, weights):
        for index, vector in zip(indices, vectors):
            result[index] = xm.add(result[index], xm.scale(vector, weight))
    return result


def feed_vector(part, prop, vector, rule):
    want = exact(vector, tol=FEED_TOLERANCE, scale=2.0)

    def check(item):
        value = item.get(prop)
        return value is not None and len(value) == 3 and want.accepts("SFVec3f", value)

    return FrameCheck(part, rule, f"{prop} = {want.show('SFVec3f')}", check)


class HAnimRig(Model):
    node = "HAnimHumanoid"
    parts = {"Root": "HAnimJoint", "Child": "HAnimJoint", "Segment": "HAnimSegment",
             "Face": "Shape", "Marker": "Shape", "Coord": "Coordinate",
             "First": "HAnimDisplacer", "Second": "HAnimDisplacer"}
    covers = ("translation", "rotation", "scale", "skeleton", "Root.translation",
              "Child.rotation", "Child.center", "Segment.displacers", "First.weight",
              "First.coordIndex", "First.displacements")
    rules = {
        "humanoid-pose": Rule("26.3.2", "The humanoid transform also places landmarks outside the joint hierarchy."),
        "joint-hierarchy": Rule("26.3.3", "The joint's pivoted transform is applied before its parent joint and humanoid transforms."),
        "displace": Rule("26.3.1", "The segment mesh adds each weighted displacement to its selected base point."),
    }
    ticks = 10
    feed_ticks = tuple(range(ticks))
    clocks = [(8, 0), (8, 3)]

    def configure(self, rng):
        def vector():
            return tuple(rng.randint(-4, 4) / 4 for _ in range(3))

        def angle():
            return rng.choice((-1.25, -0.5, 0.5, 1.25))

        self.humanoid = Pose(vector(), angle(), vector(), (2.0, 0.5, 1.0))
        self.parent = Pose(vector(), angle())
        self.child = Pose(vector(), angle(), vector())
        self.marker = vector()
        self.points = ((0, 0, 0), (2, 0, 0), (0, 2, 1))
        self.edited = ((0, 0, 0), (3, 0, 1), (0, 2, 1))
        self.offsets = (((0, 2), (vector(), vector())), ((1, 2), (vector(), vector())))
        self.initial_weights = (-0.5, 0.75)
        self.sends = [
            Send(2, "Child.rotation", "SFRotation", (0, 0, 1, angle())),
            Send(3, "First.weight", "SFFloat", rng.choice((0, 0.5, 1.0))),
            Send(4, "Root.translation", "SFVec3f", vector()),
            Send(5, "Coord.point", "MFVec3f", self.edited),
            Send(6, "Second.weight", "SFFloat", -0.5),
            Send(7, "translation", "SFVec3f", vector()),
            Send(8, "First.weight", "SFFloat", self.initial_weights[0]),
        ]

    def xml(self, name):
        points = encode("MFVec3f", self.points)
        displacers = []
        for part, ((indices, vectors), weight) in zip(("First", "Second"), zip(self.offsets, self.initial_weights)):
            attrs = attributes((("coordIndex", "MFInt32", indices),
                                ("displacements", "MFVec3f", vectors), ("weight", "SFFloat", weight)))
            displacers.append(f'<HAnimDisplacer DEF="{name}_{part}" containerField="displacers" {attrs}/>')
        marker = (
            f'<HAnimSite name="x_marker" containerField="skeleton" translation="{encode("SFVec3f", self.marker)}">'
            f'<Shape DEF="{name}_Marker"><Box/></Shape></HAnimSite>'
        )
        return (
            f'<HAnimHumanoid DEF="{name}" name="Model" {self.humanoid.attrs()}>'
            f'<HAnimJoint DEF="{name}_Root" name="humanoid_root" containerField="skeleton" {self.parent.attrs()}>'
            f'<HAnimJoint DEF="{name}_Child" name="l_hip" {self.child.attrs()}>'
            f'<HAnimSegment DEF="{name}_Segment" name="l_thigh">'
            f'<Coordinate DEF="{name}_Coord" containerField="coord" point="{points}"/>'
            f'{"".join(displacers)}'
            f'<Shape DEF="{name}_Face"><TriangleSet solid="false"><Coordinate USE="{name}_Coord"/></TriangleSet></Shape>'
            '</HAnimSegment></HAnimJoint></HAnimJoint>'
            f'{marker}</HAnimHumanoid>'
        )

    def predict(self, sends):
        p = Prediction()
        weights = list(self.initial_weights)
        points = self.points
        humanoid, parent, child = self.humanoid, self.parent, self.child
        latest = {s.tick: s for s in sends}
        for tick in range(self.clock.ticks):
            if event := latest.get(tick):
                if event.field == "translation":
                    humanoid = replace(humanoid, translation=event.value)
                elif event.field == "Root.translation":
                    parent = replace(parent, translation=event.value)
                elif event.field == "Child.rotation":
                    child = replace(child, angle=event.value[3])
                elif event.field == "Coord.point":
                    points = event.value
                else:
                    slot = 0 if event.field == "First.weight" else 1
                    weights[slot] = event.value

            def world(q):
                return humanoid.point(parent.point(child.point(q)))

            corners = displaced(points, self.offsets, weights)
            posed = list(map(world, corners))
            p.frames[tick] = [
                feed_vector("Face", "origin", world(ZERO), "joint-hierarchy"),
                feed_vector("Marker", "origin", humanoid.point(self.marker), "humanoid-pose"),
                feed_vector("Face", "boundsMin", tuple(map(min, zip(*corners))), "displace"),
                feed_vector("Face", "boundsMax", tuple(map(max, zip(*corners))), "displace"),
                feed_vector("Face", "worldMin", tuple(map(min, zip(*posed))), "joint-hierarchy"),
                feed_vector("Face", "worldMax", tuple(map(max, zip(*posed))), "joint-hierarchy"),
            ]
        return p


class HAnimMotion(Model):
    node = "HAnimMotion"
    root = "HAnimHumanoid"
    parts = {"Motion": "HAnimMotion", "Root": "HAnimJoint", "Child": "HAnimJoint"}
    outputs = {"Motion.frameIndex": "SFInt32"}
    stored = {"Motion.frameCount": "SFInt32", "Motion.frameIndex": "SFInt32", "Motion.elapsedTime": "SFTime",
              "Root.translation": "SFVec3f", "Child.translation": "SFVec3f"}
    covers = ("motions", "motionsEnabled", "Motion.frameCount", "Motion.frameIndex", "Motion.startFrame",
              "Motion.endFrame",
              "Motion.frameDuration", "Motion.frameIncrement", "Motion.elapsedTime",
              "Motion.channelsEnabled", "Motion.channels", "Motion.joints", "Motion.enabled",
              "Motion.loop", "Motion.next", "Motion.previous")
    rules = {
        "count": Rule("26.3.4", "The frame count is the number of complete groups of channel values."),
        "advance": Rule("26.3.4", "Playback begins at startFrame unless a frameIndex was supplied, then advances by frameIncrement until the cycle ends."),
        "elapsed": Rule("26.3.4", "The elapsed time since activation is visible when a new automatic frame is displayed.", "reading"),
        "paused": Rule("26.3.4", "A zero frame increment holds the current frame."),
        "manual": Rule("26.3.4", "True next and previous inputs step one frame and wrap around at the ends."),
        "gate": Rule("26.3.4", "The motion runs only when enabled by both the node and its humanoid."),
        "channels": Rule("26.3.4", "Frame values apply to the named joint and axis with enabled channels only."),
    }
    ticks = 14
    clocks = [(8, 0), (8, 3)]

    def configure(self, rng):
        self.values = [(rng.randint(1, 4), rng.randint(1, 4)) for _ in range(rng.randint(3, 5))]
        self.values = [(y + i, x + 8 * i) for i, (y, x) in enumerate(self.values)]
        self.duration = 0.25
        self.loop = rng.choice((True, False))
        self.increment = rng.choice((0, -1, 1, 1)) if self.loop else rng.choice((0, 1, 1))
        self.descending = rng.choice((True, False, False))
        if self.descending:
            self.increment = -abs(self.increment)
        self.start = len(self.values) - 1 if self.descending else 0
        self.end = 0 if self.descending else len(self.values) - 1
        self.explicit_index = self.descending and rng.choice((True, False))
        self.initial = 0 if self.explicit_index else self.start
        self.enabled = rng.choice((True, True, True, False))
        self.in_humanoid = rng.choice((True, True, True, False))
        self.child_channel = rng.choice((True, False))
        if self.increment == 0 and self.enabled and self.in_humanoid:
            self.sends = [
                Send(1, "Motion.previous", "SFBool", True),
                Send(2, "Motion.next", "SFBool", False),
                Send(4, "Motion.next", "SFBool", True),
                Send(6, "Motion.next", "SFBool", True),
                Send(8, "Motion.previous", "SFBool", True),
            ]

    def xml(self, name):
        attrs = attributes((
            ("frameDuration", "SFTime", self.duration), ("frameIncrement", "SFInt32", self.increment),
            ("startFrame", "SFInt32", self.start), ("endFrame", "SFInt32", self.end),
            ("loop", "SFBool", self.loop),
            ("enabled", "SFBool", self.enabled), ("channelsEnabled", "MFBool", [self.child_channel, True]),
            ("values", "MFFloat", [x for row in self.values for x in row]),
        ))
        if self.explicit_index:
            attrs += ' frameIndex="0"'
        return (
            f'<HAnimHumanoid DEF="{name}" name="MotionModel" motionsEnabled="{encode("SFBool", self.in_humanoid)}">'
            f'<HAnimJoint DEF="{name}_Root" name="humanoid_root" containerField="skeleton">'
            f'<HAnimJoint DEF="{name}_Child" name="l_hip"/></HAnimJoint>'
            f'<HAnimJoint USE="{name}_Root" containerField="joints"/>'
            f'<HAnimJoint USE="{name}_Child" containerField="joints"/>'
            f'<HAnimMotion DEF="{name}_Motion" containerField="motions" joints="l_hip humanoid_root" '
            f'channels="1 Yposition 1 Xposition" {attrs}/></HAnimHumanoid>'
        )

    def predict(self, sends):
        p = Prediction()
        count = len(self.values)
        manual = {s.tick: s for s in sends if s.value}
        manual_index = self.initial
        last_index = 0
        terminal_step = (count - self.initial if self.increment > 0 else self.initial + 1)
        for tick in range(self.clock.ticks):
            p.store(tick, "Motion.frameCount", exact(count), "count")
            if not (self.enabled and self.in_humanoid):
                p.store(tick, "Motion.frameIndex", exact(0), "gate")
                p.store(tick, "Root.translation", exact(ZERO), "gate")
                p.store(tick, "Child.translation", exact(ZERO), "gate")
                continue
            elapsed = tick / self.clock.fps
            steps = int(elapsed / self.duration)
            if self.increment:
                frame = self.initial + steps * self.increment
                index = frame % count if self.loop else max(0, min(frame, count - 1))
                rule = "advance"
            elif step := manual.get(tick):
                direction = 1 if step.field == "Motion.next" else -1
                manual_index = (manual_index + direction * (-1 if self.descending else 1)) % count
                index, rule = manual_index, "manual"
            else:
                index, rule = manual_index, "paused"
            p.store(tick, "Motion.frameIndex", exact(index), rule)
            if index != last_index:
                p.emit(tick, "Motion.frameIndex", exact(index), rule)
            elif tick == 0 or (not self.loop and self.increment and elapsed == terminal_step * self.duration):
                p.emit(tick, "Motion.frameIndex", exact(index), rule, MAY)
            last_index = index
            if tick and self.increment and elapsed == steps * self.duration and (self.loop or steps < terminal_step):
                p.store(tick, "Motion.elapsedTime", exact(elapsed, atol=1e-9), "elapsed")
            y, x = self.values[index]
            p.store(tick, "Root.translation", exact((x, 0, 0)), "channels")
            p.store(tick, "Child.translation", exact((0, y if self.child_channel else 0, 0)), "channels")
        return p


MODELS = [HAnimRig, HAnimMotion]
