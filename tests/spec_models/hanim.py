"""HAnim pose, displacements and motion from clauses 26 and ISO/IEC 19774.

HAnimPose places one pose of two joints, nested or side by side, in a humanoid of
three, and starts it by event, time or fraction; joint centres and translations,
loa and two poses at once are not modelled. HAnimMotionChannels plays turned and
moved joints beside an IGNORED one over part of the frames. HAnimAttachment draws a
triangle in an HAnimSegment and one in an HAnimSite inside it, under a humanoid, and
changes both transforms and both child lists."""

from __future__ import annotations

import math
import random
from dataclasses import dataclass, replace

from . import x3dmath as xm
from .framework import (
    ANY,
    MAY,
    OPEN,
    FrameCheck,
    Model,
    Prediction,
    Rule,
    Send,
    act,
    encode,
    exact,
    one_of,
)

ZERO = (0.0, 0.0, 0.0)
UNIT = (1.0, 1.0, 1.0)
# HAnimPose is new in the 4.1 draft (its 26.3.5), and rules cite the 4.0 clause of the
# humanoid whose skeleton it poses. The fields' meaning is in ISO/IEC 19774-1 2.1 WD 6.6.
POSE = "26.3.2"
FEED_TOLERANCE = 8e-6  # feed vectors are printed with six significant digits


def attributes(fields):
    return " ".join(f'{name}="{encode(ftype, value)}"' for name, ftype, value in fields)


def axis_angle(q):
    """The SFRotation of a unit quaternion (w, x, y, z)."""
    if q[0] < 0:
        q = xm.scale(q, -1.0)
    s = xm.norm(q[1:])
    if s < 1e-12:
        return (0.0, 0.0, 1.0, 0.0)
    return (q[1] / s, q[2] / s, q[3] / s, 2 * math.atan2(s, q[0]))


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
    covers = ("translation", "rotation", "scale", "center", "skeleton", "Root.translation",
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
            f'<HAnimJoint DEF="{name}_Root" name="humanoid_root" containerField="skeleton" {self.parent.attrs()}{self.notes("Root")}>'
            f'<HAnimJoint DEF="{name}_Child" name="l_hip" {self.child.attrs()}{self.notes("Child")}>'
            f'<HAnimSegment DEF="{name}_Segment" name="l_thigh">'
            f'<Coordinate DEF="{name}_Coord" containerField="coord" point="{points}"/>'
            f'{"".join(displacers)}'
            f'<Shape DEF="{name}_Face"><TriangleSet solid="false"><Coordinate USE="{name}_Coord"/></TriangleSet></Shape>'
            f'{self.inside(name)}</HAnimSegment></HAnimJoint></HAnimJoint>'
            f'{marker}{self.lists(name)}</HAnimHumanoid>'
        )

    # What HAnimReference adds to the rig.

    def notes(self, joint):
        """More attributes of a joint."""
        return ""

    def inside(self, name):
        """More children of the segment."""
        return ""

    def lists(self, name):
        """More children of the humanoid."""
        return ""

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


class HAnimReference(HAnimRig):
    """The rig with the fields that describe it for tools, and a mesh of its own at a site."""

    further = True
    parts = {**HAnimRig.parts, "Site": "HAnimSite", "Patch": "Shape", "Spot": "Coordinate",
             "Move": "HAnimDisplacer"}
    outputs = {**{f"{j}.{f}": "SFFloat" for j in ("Root", "Child") for f in ("minAngle", "maxAngle")},
               **{f"{j}.{f}": "MFFloat" for j in ("Root", "Child") for f in ("llimit", "ulimit")},
               "skeletalConfiguration": "SFString", "Site.meshVertexIndex": "SFInt32", "Site.purpose": "SFString"}
    stored = outputs
    covers = ("joints", "segments", "sites", "viewpoints", "skeletalConfiguration", "Site.coord", "Site.displacers",
              "Site.meshVertexIndex", "Site.purpose", "Move.weight",
              *(f"{j}.{f}" for j in ("Root", "Child") for f in ("minAngle", "maxAngle", "llimit", "ulimit")))
    rules = {
        "limits": Rule("26.3.3", "The limits of a joint are for information. Whatever they are, the joint "
                       "is drawn at its own rotation."),
        "lists": Rule("26.3.2", "joints, segments, sites and viewpoints name nodes that are in the skeleton "
                      "already, and nothing is drawn a second time.", "reading"),
        "site-mesh": Rule("26.3.6", "The displacers of a site move the points of its coord, as those of a "
                          "segment move its own.", "reading"),
        "described": Rule("26.3.2", "skeletalConfiguration, meshVertexIndex and purpose describe the model "
                          "for tools: an event stores the value and sends it on."),
    }
    TYPES = {"minAngle": "SFFloat", "maxAngle": "SFFloat", "llimit": "MFFloat", "ulimit": "MFFloat"}

    def configure(self, rng):
        super().configure(rng)

        def narrow():
            """Limits that shut out every rotation of the rig."""
            low = rng.randint(6, 10) / 4
            return {"minAngle": low, "maxAngle": low + 0.25, "llimit": [low] * 3, "ulimit": [low + 0.25] * 3}

        self.limits = {joint: narrow() for joint in ("Root", "Child")}
        self.present = {field: rng.random() < 0.7 for field in ("joints", "segments", "sites", "viewpoints")}
        self.about = {"skeletalConfiguration": rng.choice(("BASIC", "custom")),
                      "Site.meshVertexIndex": rng.randint(-1, 2), "Site.purpose": rng.choice(("", "VIEW", "TIP"))}
        self.spot = Pose(tuple(rng.randint(-4, 4) / 4 for _ in range(3)), rng.choice((-0.5, 0.75)))
        self.spot_offsets = (((1, 2), tuple(tuple(rng.randint(-4, 4) / 4 for _ in range(3)) for _ in range(2))),)
        self.spot_weight = rng.choice((0.5, 1.0))
        self.sends += [
            Send(1, "Site.purpose", "SFString", rng.choice(("POINT", "CONNECTION"))),
            Send(1, "Site.meshVertexIndex", "SFInt32", rng.randint(3, 6)),
            Send(2, "skeletalConfiguration", "SFString", "other"),
            Send(4, "Move.weight", "SFFloat", rng.choice((0.0, -1.0, 2.0)))]
        for tick, field in enumerate(self.TYPES, 3):
            self.sends.append(Send(tick, f"{rng.choice(('Root', 'Child'))}.{field}", self.TYPES[field],
                                   narrow()[field]))

    def notes(self, joint):
        return " " + attributes((f, self.TYPES[f], v) for f, v in self.limits[joint].items())

    def inside(self, name):
        (indices, vectors), = self.spot_offsets
        moved = attributes((("coordIndex", "MFInt32", indices), ("displacements", "MFVec3f", vectors),
                            ("weight", "SFFloat", self.spot_weight)))
        about = attributes((("meshVertexIndex", "SFInt32", self.about["Site.meshVertexIndex"]),
                            ("purpose", "SFString", self.about["Site.purpose"])))
        return (f'<HAnimSite DEF="{name}_Site" name="l_thigh_view" {self.spot.attrs()} {about}>'
                f'<Coordinate DEF="{name}_Spot" containerField="coord" point="{encode("MFVec3f", self.points)}"/>'
                f'<HAnimDisplacer DEF="{name}_Move" containerField="displacers" {moved}/>'
                f'<Shape DEF="{name}_Patch"><TriangleSet solid="false"><Coordinate USE="{name}_Spot"/></TriangleSet>'
                '</Shape><Viewpoint/></HAnimSite>')

    def lists(self, name):
        nodes = {"joints": ("HAnimJoint", ("Root", "Child")), "segments": ("HAnimSegment", ("Segment",)),
                 "sites": ("HAnimSite", ("Site",)), "viewpoints": ("HAnimSite", ("Site",))}
        return "".join(f'<{kind} USE="{name}_{part}" containerField="{field}"/>'
                       for field, (kind, parts) in nodes.items() if self.present[field] for part in parts)

    def xml(self, name):
        text = super().xml(name)
        return text.replace('name="Model"', 'name="Model" skeletalConfiguration="'
                            f'{self.about["skeletalConfiguration"]}"', 1)

    def predict(self, sends):
        own = {"Site.purpose", "Site.meshVertexIndex", "skeletalConfiguration", "Move.weight",
               *(f"{j}.{f}" for j in ("Root", "Child") for f in self.TYPES)}
        base = super().predict([s for s in sends if s.field not in own])
        p = Prediction()
        pose = (self.humanoid, self.parent, self.child)
        weight = self.spot_weight
        for field, value in self.about.items():
            p.initial[field] = (exact(value), "described")
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick):
                if s.field == "Move.weight":
                    weight = s.value
                elif s.field in own:
                    rule = "limits" if s.field.split(".")[-1] in self.TYPES else "described"
                    p.emit(tick, s.field, exact(s.value), rule)
                    p.store(tick, s.field, exact(s.value), rule)
                elif s.field == "translation":
                    pose = (replace(pose[0], translation=s.value), *pose[1:])
                elif s.field == "Root.translation":
                    pose = (pose[0], replace(pose[1], translation=s.value), pose[2])
                elif s.field == "Child.rotation":
                    pose = (*pose[:2], replace(pose[2], angle=s.value[3]))
            corners = displaced(self.points, self.spot_offsets, (weight,))
            origin = self.spot.point(ZERO)
            for part in reversed(pose):
                origin = part.point(origin)
            p.frames[tick] = [replace(check, rule="limits") for check in base.frames[tick]] + [
                feed_vector("Patch", "origin", origin, "limits"),
                feed_vector("Patch", "boundsMin", tuple(map(min, zip(*corners))), "site-mesh"),
                feed_vector("Patch", "boundsMax", tuple(map(max, zip(*corners))), "site-mesh"),
                *(FrameCheck(f"{part}@2", "lists", "drawn once", lambda item: not item)
                  for part in ("Face", "Patch"))]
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


class HAnimPose(Model):
    """One pose drives two named joints of a humanoid whose third joint it leaves out."""

    node = "HAnimPose"
    root = "HAnimHumanoid"
    parts = {"Pose": "HAnimPose", "Root": "HAnimJoint", "Knee": "HAnimJoint",
             "Free": "HAnimJoint", "PoseKnee": "HAnimJoint"}
    outputs = {"Pose.isActive": "SFBool"}
    stored = {"Pose.isActive": "SFBool", "PoseKnee.rotation": "SFRotation",
              **{f"{joint}.{name}": kind for joint in ("Root", "Knee", "Free")
                 for name, kind in (("rotation", "SFRotation"), ("scale", "SFVec3f"))}}
    covers = ("children", "poses", "Pose.children", "Pose.commencePose", "Pose.set_startTime",
              "Pose.set_fraction", "Pose.resetAllJoints", "Pose.transitionDuration",
              "Pose.enabled", "Pose.isActive")
    rules = {
        "match": Rule(POSE, "When the transition ends, the skeleton joint named like a pose joint "
                      "has that joint's rotation and scale."),
        "unmatched": Rule(POSE, "Skeleton joints the pose does not name, and all joints before a "
                          "pose starts, keep their values."),
        "holder": Rule(POSE, "A pose works the same in poses and in children."),
        "source": Rule(POSE, "The pose's own joints do not change during the animation."),
        "duration": Rule(POSE, "transitionDuration is the time taken from the current values to "
                         "the pose, for every joint; zero applies the pose at once."),
        "between": Rule(POSE, "Between its ends a transition moves in proportion to the elapsed "
                        "time, along the shortest arc for rotations; the draft names no method.",
                        "reading"),
        "start": Rule(POSE, "commencePose TRUE starts the transition at its timestamp and "
                      "set_startTime at the time it carries."),
        "active": Rule(POSE, "isActive reports TRUE when a transition starts and FALSE when it "
                       "finishes or is stopped."),
        "instant-active": Rule(POSE, "What isActive sends for a transition of zero seconds is not "
                               "stated.", "open"),
        "fraction-ends": Rule(POSE, "set_fraction 0 leaves the joints unchanged and 1 applies the "
                              "pose fully."),
        "fraction": Rule(POSE, "A fraction between 0 and 1 blends in proportion from the values "
                         "the joints had at the first fraction.", "reading"),
        "stop": Rule(POSE, "enabled FALSE stops a running transition, and the joints stay where "
                     "they were.", "reading"),
        "disabled": Rule(POSE, "A disabled pose cannot be started, and enabling it does not start "
                         "one."),
        "reset": Rule(POSE, "resetAllJoints returns every skeleton joint, named by the pose or "
                      "not, to the default pose."),
    }
    ticks = 26
    clocks = [(8, 0), (8, 3), (16, 1024)]
    JOINTS = {"Root": "humanoid_root", "Knee": "l_knee", "Free": "r_knee"}

    def configure(self, rng):
        def rotation():
            axis = rng.choice(((1, 0, 0), (0, 1, 0), (0, 0, 1), (0.6, 0, 0.8), (0, -0.6, 0.8)))
            return (*axis, rng.choice((-1.25, -0.5, 0.25, 0.75, 1.5)))

        def scale():
            return tuple(rng.choice((0.5, 1.0, 1.5, 2.0)) for _ in range(3))

        self.initial = {joint: (rotation(), scale()) for joint in self.JOINTS}
        self.pose = {joint: (rotation(), scale()) for joint in ("Root", "Knee")}
        self.nested = rng.choice((True, False))
        self.held = rng.choice(("children", "poses"))       # the humanoid's field that holds the pose
        self.kind = rng.choice(("commence", "commence", "schedule", "fraction", "stop", "disabled"))
        self.steps = rng.choice((0, 2, 4, 8)) if self.kind in ("commence", "schedule") else 8
        when = rng.randint(2, 6)
        if self.kind == "commence":
            self.sends = [Send(when, "Pose.commencePose", "SFBool", True)]
        elif self.kind == "schedule":
            begin = self.clock.time(when + rng.randint(1, 5))
            self.sends = [Send(when, "Pose.set_startTime", "SFTime", begin)]
        elif self.kind == "fraction":
            values = (0.0, *rng.sample((0.25, 0.5, 0.75), 2), 1.0)
            if rng.random() < 0.5:
                values = values[1:]
            self.sends = [Send(when + 2 * i, "Pose.set_fraction", "SFFloat", f)
                          for i, f in enumerate(values)]
        elif self.kind == "stop":
            self.sends = [Send(when, "Pose.commencePose", "SFBool", True),
                          Send(when + rng.randint(2, 6), "Pose.enabled", "SFBool", False),
                          Send(17, "Pose.enabled", "SFBool", True)]
        else:
            trigger = rng.choice((("Pose.commencePose", "SFBool", True),
                                  ("Pose.set_fraction", "SFFloat", 1.0)))
            self.sends = [Send(1, "Pose.enabled", "SFBool", False), Send(when, *trigger),
                          Send(12, "Pose.enabled", "SFBool", True)]
        self.sends.append(Send(22, "Pose.resetAllJoints", "SFBool", True))

    def xml(self, name):
        def joint(part, values, inner="", field="children"):
            attrs = attributes((("rotation", "SFRotation", values[0]), ("scale", "SFVec3f", values[1])))
            return (f'<HAnimJoint DEF="{name}_{part}" name="{self.JOINTS[part.removeprefix("Pose")]}" '
                    f'containerField="{field}" {attrs}>{inner}</HAnimJoint>')

        limbs = joint("Knee", self.initial["Knee"]) + joint("Free", self.initial["Free"])
        knee = joint("PoseKnee", self.pose["Knee"])
        posed = (joint("PoseRoot", self.pose["Root"], knee) if self.nested
                 else joint("PoseRoot", self.pose["Root"]) + knee)
        return (f'<HAnimHumanoid DEF="{name}" name="PoseModel">'
                f'{joint("Root", self.initial["Root"], limbs, "skeleton")}'
                f'<HAnimPose DEF="{name}_Pose" name="posed" containerField="{self.held}" '
                f'transitionDuration="{encode("SFTime", self.steps / self.clock.fps)}">{posed}'
                '<HAnimJoint name="r_wrist" rotation="1 0 0 1"/></HAnimPose></HAnimHumanoid>')

    def blend(self, joint, s):
        """The joint's rotation and scale a fraction s of the way to the pose."""
        (r0, s0), (r1, s1) = self.initial[joint], self.pose[joint]
        return axis_angle(xm.quat_slerp(xm.quat(r0), xm.quat(r1), s)), xm.lerp(s0, s1, s)

    def predict(self, sends):
        p = Prediction()
        enabled, running, reset = True, False, False
        start = None            # the tick a transition began or will begin
        places = (0.0,)         # how far the joints are towards the pose
        rule = "unmatched"
        by_tick = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        p.emit(0, "Pose.isActive", exact(False), "active", MAY)
        for tick in range(self.clock.ticks):
            running = running or (enabled and tick == start)
            for s in by_tick.get(tick, ()):
                if s.field == "Pose.resetAllJoints":
                    reset = True
                elif s.field == "Pose.enabled":
                    enabled = s.value
                    if not enabled and running:
                        # The stop comes before or after this tick's step.
                        places = tuple((t - start) / self.steps for t in (tick - 1, tick))
                        running, start, rule = False, None, "stop"
                        p.emit(tick, "Pose.isActive", exact(False), "active")
                elif not enabled:
                    rule = "disabled"
                elif s.field == "Pose.commencePose":
                    start, running = tick, True
                elif s.field == "Pose.set_startTime":
                    start = round((s.value - self.clock.t0) * self.clock.fps)
                else:
                    places = (s.value,)
                    rule = "fraction-ends" if s.value in (0.0, 1.0) else "fraction"
            if running:
                done = (tick - start) / self.steps if self.steps else 1.0
                if tick == start:
                    p.note("start")
                    if self.held == "poses":
                        p.note("holder")
                    if self.steps:
                        p.emit(tick, "Pose.isActive", exact(True), "active")
                    else:
                        p.emit(tick, "Pose.isActive", ANY, "instant-active", OPEN)
                elif done == 1.0:
                    p.note("duration")
                    p.emit(tick, "Pose.isActive", exact(False), "active")
                places, rule = (done,), "match" if done == 1.0 else "between"
                if done == 1.0:
                    running, start = False, None
            p.store(tick, "Pose.isActive", exact(running), "active")
            p.store(tick, "PoseKnee.rotation", exact(self.pose["Knee"][0]), "source")
            for joint in self.JOINTS:
                if reset:
                    values, why = [((0, 0, 1, 0), UNIT)], "reset"
                elif joint == "Free":
                    values, why = [self.initial[joint]], "unmatched"
                else:
                    values, why = [self.blend(joint, f) for f in places], rule
                p.store(tick, f"{joint}.rotation", one_of(*(v[0] for v in values)), why)
                p.store(tick, f"{joint}.scale", one_of(*(v[1] for v in values)), why)
        return p


ROTATIONS = {"Xrotation": (1, 0, 0), "Yrotation": (0, 1, 0), "Zrotation": (0, 0, 1)}


def compose(channels):
    """The turn made by (rotation type, degrees) pairs, each about the axes the last left."""
    q = (1.0, 0.0, 0.0, 0.0)
    for kind, degrees in channels:
        q = xm.quat_mul(q, xm.quat((*ROTATIONS[kind], math.radians(degrees))))
    return axis_angle(q)


class HAnimMotionChannels(Model):
    """Rotation and position channels, an ignored joint and a frame range within the data."""

    node = "HAnimMotion"
    root = "HAnimHumanoid"
    solo = True             # a second model of HAnimMotion, in scenes of its own
    parts = {"Motion": "HAnimMotion", "Root": "HAnimJoint", "Hip": "HAnimJoint"}
    outputs = {"Motion.cycleTime": "SFTime"}
    stored = {"Motion.frameCount": "SFInt32", "Motion.frameIndex": "SFInt32",
              "Root.translation": "SFVec3f", "Root.rotation": "SFRotation",
              "Hip.translation": "SFVec3f", "Hip.rotation": "SFRotation"}
    covers = ("Motion.channels", "Motion.joints", "Motion.values", "Motion.channelsEnabled",
              "Motion.startFrame", "Motion.endFrame", "Motion.cycleTime", "Motion.frameCount",
              "Motion.next", "Motion.previous", "Motion.frameIndex")
    rules = {
        "rotation": Rule("26.3.4", "A joint's rotation channels, in degrees, form one rotation "
                         "taken in the order the channels are listed, each about the joint's own "
                         "axes as the ones before it left them.", "reading"),
        "position": Rule("26.3.4", "Position channels set the named components of the translation."),
        "ignored": Rule("26.3.4", "The channels of the joint name IGNORED take their place in the "
                        "values and move no joint."),
        "mask": Rule("26.3.4", "A channel whose channelsEnabled entry is FALSE is not applied; "
                     "one past the end of the list is, and further entries are ignored."),
        "count": Rule("26.3.4", "frameCount is the number of whole sets of channel values."),
        "range": Rule("26.3.4", "Playback runs from startFrame through endFrame and, looping, "
                      "begins again at startFrame."),
        "cycle": Rule("26.3.4", "cycleTime is sent at the initial start and at the beginning of "
                      "each new cycle, with that time."),
        "step": Rule("26.3.4", "next past endFrame returns to startFrame, and previous before "
                     "startFrame goes to endFrame."),
        "select": Rule("26.3.4", "frameIndex chooses the frame, and a value past the data "
                       "is held to its last frame."),
    }
    ticks = 18
    clocks = [(8, 0), (8, 3)]

    def configure(self, rng):
        kinds = list(ROTATIONS)
        self.hip = rng.sample(kinds, rng.choice((2, 3, 3)))
        if rng.random() < 0.5:
            self.hip = ["Zposition", "Xposition", *self.hip]
        self.skip = rng.sample(["Xposition", *kinds], rng.randint(1, 3))
        self.top = ["Xposition", "Yposition", "Zposition", *rng.sample(kinds, 3)]
        width = len(self.hip) + len(self.skip) + len(self.top)
        self.enabled = [rng.random() < 0.8 for _ in range(rng.choice((0, 2, width, width + 2)))]
        self.count = rng.randint(4, 6)
        spare = rng.choice((0, 0, 1, 2))        # values of a set that is not whole
        self.values = [float(rng.randint(-85, 85)) for _ in range(self.count * width + spare)]
        self.separator = rng.choice((" ", ", ", ","))
        self.start = rng.randint(0, 1)
        self.end = rng.randint(self.start + 1, self.count - 1)
        self.manual = rng.random() < 0.4
        if self.manual:
            self.sends = [Send(1, "Motion.previous", "SFBool", True),
                          Send(3, "Motion.next", "SFBool", True),
                          Send(5, "Motion.next", "SFBool", True)]
            if self.start == 0 and self.end == self.count - 1:
                self.sends += [Send(8, "Motion.frameIndex", "SFInt32", self.count + 2),
                               Send(10, "Motion.frameIndex", "SFInt32", 1)]

    def xml(self, name):
        groups = (self.hip, self.skip, self.top)
        channels = self.separator.join(str(t) for g in groups for t in (len(g), *g))
        attrs = attributes((
            ("frameDuration", "SFTime", 0.25), ("frameIncrement", "SFInt32", 0 if self.manual else 1),
            ("startFrame", "SFInt32", self.start), ("endFrame", "SFInt32", self.end),
            ("loop", "SFBool", True), ("channelsEnabled", "MFBool", self.enabled),
            ("values", "MFFloat", self.values)))
        return (f'<HAnimHumanoid DEF="{name}" name="ChannelModel">'
                f'<HAnimJoint DEF="{name}_Root" name="humanoid_root" containerField="skeleton">'
                f'<HAnimJoint DEF="{name}_Hip" name="l_hip"/></HAnimJoint>'
                f'<HAnimMotion DEF="{name}_Motion" name="clip" containerField="motions" '
                f'joints="{self.separator.join(("l_hip", "IGNORED", "humanoid_root"))}" '
                f'channels="{channels}" {attrs}/></HAnimHumanoid>')

    def frame(self, index):
        """Each named joint's translation and rotation in one frame."""
        at = index * (len(self.hip) + len(self.skip) + len(self.top))
        slot, out = 0, {}
        for joint, kinds in (("Hip", self.hip), (None, self.skip), ("Root", self.top)):
            place, turns = [0.0, 0.0, 0.0], []
            for kind in kinds:
                if slot >= len(self.enabled) or self.enabled[slot]:
                    if kind in ROTATIONS:
                        turns.append((kind, self.values[at + slot]))
                    else:
                        place["XYZ".index(kind[0])] = self.values[at + slot]
                slot += 1
            if joint:
                out[joint] = tuple(place), compose(turns)
        return out

    def predict(self, sends):
        p = Prediction()
        by_tick = {s.tick: s for s in sends}
        index, rule = self.start, "range"
        span = self.end - self.start + 1
        for tick in range(self.clock.ticks):
            begins = tick == 0
            if self.manual:
                event = by_tick.get(tick)
                if event and event.field == "Motion.frameIndex":
                    index, rule = min(event.value, self.count - 1), "select"
                elif event:
                    step = 1 if event.field == "Motion.next" else -1
                    index, rule = self.start + (index - self.start + step) % span, "step"
            else:
                steps, partial = divmod(tick, 2)
                index = self.start + steps % span
                begins = not partial and steps % span == 0
            if begins:
                p.emit(tick, "Motion.cycleTime", exact(self.clock.time(tick), atol=1e-9), "cycle")
            p.store(tick, "Motion.frameCount", exact(self.count), "count")
            p.store(tick, "Motion.frameIndex", exact(index), rule)
            for joint, (place, turn) in self.frame(index).items():
                masked = joint == "Hip" and not all(self.enabled[:len(self.hip)])
                p.store(tick, f"{joint}.translation", exact(place), "mask" if masked else "position")
                p.store(tick, f"{joint}.rotation", exact(turn), "mask" if masked else
                        "ignored" if joint == "Root" else "rotation")
        return p


TRANSFORM = {"translation": "SFVec3f", "rotation": "SFRotation", "center": "SFVec3f",
             "scale": "SFVec3f", "scaleOrientation": "SFRotation"}


def placed(point, fields):
    """10.4.4: P' = T x C x R x SR x S x -SR x -C x P."""
    turn, tilt = xm.quat(fields["rotation"]), xm.quat(fields["scaleOrientation"])
    q = xm.rotate(xm.quat_conj(tilt), xm.sub(point, fields["center"]))
    q = tuple(x * s for x, s in zip(q, fields["scale"]))
    q = xm.rotate(turn, xm.rotate(tilt, q))
    return xm.add(xm.add(q, fields["center"]), fields["translation"])


class HAnimAttachment(Model):
    """Shapes attached to a segment and to a site in it, moved, taken off and put back."""

    node = "HAnimSite"
    root = "HAnimHumanoid"
    parts = {"Segment": "HAnimSegment", "Site": "HAnimSite", "Skin": "Shape", "Hat": "Shape"}
    covers = (*TRANSFORM, *(f"Site.{f}" for f in TRANSFORM),
              *(f"{part}.{f}" for part in ("Segment", "Site")
                for f in ("children", "addChildren", "removeChildren")))
    rules = {
        "humanoid": Rule("26.3.2", "The humanoid's transform, scaleOrientation and centre included, "
                                   "places the shapes of its segments."),
        "site": Rule("26.3.6", "The site's transform places its children in the frame of its segment."),
        "detached": Rule("10.2.1", "A child taken out by removeChildren, or left out of a new children "
                                   "list, is no longer drawn."),
        "attached": Rule("10.2.1", "A child put back by addChildren or children is drawn again."),
    }
    ticks = 16
    feed_ticks = tuple(range(ticks))
    clocks = [(8, 0), (8, 3)]
    CORNERS = ((0.0, 0.0, 0.0), (2.0, 0.0, 0.5), (0.0, 1.0, -1.0))

    @staticmethod
    def draw(rng: random.Random, name: str):
        def turn():
            axis = rng.choice(((1, 0, 0), (0, 1, 0), (0, 0.6, 0.8), (0.6, 0, -0.8)))
            return (*axis, rng.choice((-2.0, -0.5, 0.75, 1.5)))

        if name == "scale":
            return tuple(rng.choice((0.5, 1.0, 2.0)) for _ in range(3))
        return turn() if TRANSFORM[name] == "SFRotation" else tuple(rng.randint(-4, 4) / 4 for _ in range(3))

    def configure(self, rng: random.Random) -> None:
        self.body = {f: self.draw(rng, f) for f in TRANSFORM}
        self.site = {f: self.draw(rng, f) for f in TRANSFORM}
        for k in range(1, self.ticks):
            part = rng.choice(("Segment", "Site"))
            child = "Skin" if part == "Segment" else "Hat"
            pick = rng.random()
            if pick < 0.5:
                name = rng.choice(list(TRANSFORM))
                sub = rng.choice(("", "Site."))
                self.sends.append(Send(k, sub + name, TRANSFORM[name], self.draw(rng, name)))
            elif pick < 0.8:
                verb = rng.choice(("removeChildren", "removeChildren", "addChildren"))
                self.sends.append(act(k, f"send {{name}}_{part}.{verb} {{name}}_{child}"))
            elif pick < 0.9:
                # The whole list of the segment: its site always, its shape perhaps.
                shape = rng.choice((" {name}_Skin", ""))
                self.sends.append(act(k, "send {name}_Segment.children {name}_Site" + shape))

    def xml(self, name: str) -> str:
        def shape(part):
            return (f'<Shape DEF="{name}_{part}"><TriangleSet solid="false"><Coordinate '
                    f'point="{encode("MFVec3f", self.CORNERS)}"/></TriangleSet></Shape>')

        def attrs(fields):
            return attributes((f, TRANSFORM[f], v) for f, v in fields.items())

        return (f'<HAnimHumanoid DEF="{name}" name="Wearer" {attrs(self.body)}>'
                '<HAnimJoint name="humanoid_root" containerField="skeleton">'
                f'<HAnimSegment DEF="{name}_Segment" name="sacrum">'
                f'<HAnimSite DEF="{name}_Site" name="sacrum_pt" {attrs(self.site)}>{shape("Hat")}</HAnimSite>'
                f'{shape("Skin")}</HAnimSegment></HAnimJoint></HAnimHumanoid>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        body, site = dict(self.body), dict(self.site)
        shown = {"Skin": True, "Hat": True}
        edited: set[str] = set()
        by_tick = {s.tick: s for s in sends}
        for tick in range(self.clock.ticks):
            s = by_tick.get(tick)
            if s is not None and s.field == "send":
                verb, _, children = s.value.partition(".")[2].partition(" ")
                part = "Hat" if "_Site." in s.value else "Skin"
                shown[part] = verb == "addChildren" or (verb == "children" and "_Skin" in children)
                edited.add(part)
            elif s is not None:
                fields = site if s.field.startswith("Site.") else body
                fields[s.field.rpartition(".")[2]] = s.value
            p.frames[tick] = []
            for part in shown:
                if not shown[part]:
                    p.frames[tick].append(FrameCheck(part, "detached", "not drawn", lambda item: not item))
                    continue

                def world(q, hat=part == "Hat"):
                    return placed(placed(q, site) if hat else q, body)

                corners = [world(q) for q in self.CORNERS]
                rule = "site" if part == "Hat" else "humanoid"
                if part in edited:
                    p.frames[tick].append(FrameCheck(part, "attached", "drawn", bool))
                p.frames[tick] += [
                    feed_vector(part, "origin", world(ZERO), rule),
                    feed_vector(part, "worldMin", tuple(map(min, zip(*corners))), rule),
                    feed_vector(part, "worldMax", tuple(map(max, zip(*corners))), rule),
                ]
        return p


MODELS = [HAnimRig, HAnimReference, HAnimMotion, HAnimPose, HAnimMotionChannels, HAnimAttachment]
