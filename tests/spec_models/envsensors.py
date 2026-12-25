"""Environmental sensors (ISO/IEC 19775-1 clause 22), read from the clause.

VisibilitySensor: a box in a Transform of its own, seen by the viewer from
near the origin. A box whose centre lies within a cone of 80% of half the
field of view, beyond the near plane, is visible for any aspect ratio; a box
wholly behind the viewer is not; anything between is left open, because the
runner's aspect ratio is not part of the scene.

TransformSensor: the target is a Transform, holding a small Box or nothing,
under a fixed parent Transform; the sensor sits in a Transform of its own.
Inputs move the target and the sensor's frame and change the sensor. Whether
a Box target is in the region is decided only where every bounding convention
agrees (the Box inside the region with room for its rotated bounds, or clear
of it by as much); in between is left open.

ProximitySensor: each case is a sensor in a Transform (translation, rotation,
uniform scale) beside a bound Viewpoint at the origin, so the viewer's world
pose is the runner's head pose (x3d_scene_run's "viewer" action). The model
carries the viewer into the sensor's coordinate system itself, and interpolates
enter and exit times along the straight line between two ticks' positions
(22.4.1).

Inputs: a viewer pose at tick 0, then at most one input per tick: a new pose,
or an event to the sensor. Poses lie clear of the box faces, so whether the
viewer is inside is never decided by rounding; a pose that a later change of
center or size brings near a face, or a line between two outside poses that
crosses the box, is left open.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import ANY, MAY, NEVER, OPEN, Model, Prediction, Rule, Send, act, exact, one_of
from ._pointing_detail import attr, draw_rotation, f32v, invert, point, transform, transform_attrs

FACE_MARGIN = 0.02      # in sensor coordinates; poses this near a face are drawn again


def pose_text(position, rotation) -> str:
    return "viewer " + " ".join(xm.fmt32(x) for x in (*position, *rotation))


def parse_pose(text: str):
    nums = [float(x) for x in text.split()[1:]]
    return tuple(nums[:3]), tuple(nums[3:])


def quat_rotation(q):
    w, x, y, z = q
    w = max(-1.0, min(1.0, w))
    n = math.sqrt(x * x + y * y + z * z)
    if n < 1e-12:
        return (0.0, 0.0, 1.0, 0.0)
    return (x / n, y / n, z / n, 2 * math.acos(w))


def same_rotation(a, b) -> bool:
    return abs(xm.dot(xm.quat(a), xm.quat(b))) > 1 - 1e-9


def side(p, center, size):
    """True inside the box, False outside, None within FACE_MARGIN of a face."""
    gap = min(size[i] / 2 - abs(p[i] - center[i]) for i in range(3))
    if abs(gap) < FACE_MARGIN:
        return None
    return gap > 0


def crossing(a, b, center, size):
    """The parameters along a + s (b - a) where the line enters and leaves the box."""
    enter, leave = -math.inf, math.inf
    for i in range(3):
        lo, hi = center[i] - size[i] / 2, center[i] + size[i] / 2
        d = b[i] - a[i]
        if abs(d) < 1e-12:
            if not lo < a[i] < hi:
                return None
            continue
        t0, t1 = (lo - a[i]) / d, (hi - a[i]) / d
        if t0 > t1:
            t0, t1 = t1, t0
        enter, leave = max(enter, t0), min(leave, t1)
    return (enter, leave) if enter < leave else None


class ProximitySensor(Model):
    node = "ProximitySensor"
    solo = True
    parts = {"VP": "Viewpoint", "Nav": "NavigationInfo"}
    outputs = {"isActive": "SFBool", "enterTime": "SFTime", "exitTime": "SFTime",
               "position_changed": "SFVec3f", "orientation_changed": "SFRotation",
               "centerOfRotation_changed": "SFVec3f"}
    stored = {"enabled": "SFBool", "center": "SFVec3f", "size": "SFVec3f"}
    covers = ("enabled", "center", "size", "isActive", "enterTime", "exitTime",
              "position_changed", "orientation_changed", "centerOfRotation_changed")
    rules = {
        "load": Rule(
            "22.4.1", "A sensor read from the file with the viewer inside sends isActive TRUE, "
            "enterTime (the time of the first tick), position_changed and orientation_changed."),
        "enter": Rule(
            "22.4.1", "When the viewer enters the box the sensor sends isActive TRUE and "
            "enterTime."),
        "enter-time": Rule(
            "22.4.1", "enterTime is interpolated: the time at which the straight line between "
            "the previous and the current tick's viewer positions first meets the box."),
        "exit": Rule(
            "22.4.1", "When the viewer leaves the box the sensor sends isActive FALSE and "
            "exitTime."),
        "exit-time": Rule(
            "22.4.1", "exitTime is interpolated: the time at which that line leaves the box."),
        "enter-pose": Rule(
            "22.4.1", "Entering sends position_changed and orientation_changed: the viewer's "
            "current pose in the sensor's coordinate system."),
        "exit-pose": Rule(
            "22.4.1", "Leaving sends position_changed and orientation_changed where the value "
            "differs from the last one sent; the position is the viewer's current one or the "
            "point where the line left the box, the orientation the current or the previous "
            "one. An unchanged output may be sent again (finding AUD-ENV-4).", "reading"),
        "pose": Rule(
            "22.4.1", "While the viewer is inside, a change of its position or orientation in "
            "the sensor's coordinate system sends position_changed or orientation_changed with "
            "the new value."),
        "per-field": Rule(
            "22.4.1", "Between entry and exit each pose output is sent only when its own value "
            "changes (finding ENV-04); a turn of the head alone sends no position_changed.",
            "reading"),
        "enable-enter": Rule(
            "22.4.1", "Enabling the sensor with the viewer inside sends isActive TRUE, enterTime "
            "(the current time) and the pose."),
        "disable-exit": Rule(
            "22.4.1", "Disabling an active sensor sends isActive FALSE and exitTime, the current "
            "time (finding AUD-ENV-2).", "reading"),
        "region": Rule(
            "22.4.1", "A change of center or size that puts the viewer inside or outside the "
            "box sends isActive and, on entry, the pose, as moving across a face does.",
            "reading"),
        "disabled": Rule("22.4.1", "A disabled sensor sends no events."),
        "zero-volume": Rule(
            "22.4.1", "A box with a zero size component cannot generate events."),
        "lookat": Rule(
            "22.4.1", "centerOfRotation_changed is generated only when the bound NavigationInfo "
            "includes LOOKAT; this one has type NONE."),
        "store": Rule("22.3.1", "enabled, center and size hold the last value received."),
        "region-time": Rule(
            "22.4.1", "A change of center or size that moves the box onto or off a still viewer "
            "enters or leaves at the time of the change: there is no motion to interpolate"
            " (finding PROX-ENTRY-WITHOUT-MOTION).",
            "reading"),
        "disable-pose": Rule(
            "22.4.1", "Whether disabling sends the pose is not stated.", "open"),
        "pass-through": Rule(
            "22.4.1", "A line between two outside positions that crosses the box would enter "
            "and leave in one timestamp, which 4.4.8.3 forbids; it is not compared.", "open"),
        "boundary": Rule(
            "22.4.1", "A viewer within 0.02 of a face, after a change of center or size, is not "
            "compared until it is clear of the faces again.", "open"),
    }

    # ---- generation

    fixed_center = False        # True for a sensor whose box stays where it was read

    def draw_frame(self, rng: random.Random) -> None:
        """The sensor's coordinate system and the box's centre in it."""
        s = rng.choice([1.0, 1.0, 0.5, 2.0, xm.f32(rng.uniform(0.5, 2.0))])
        self.frame_t = f32v([rng.uniform(-3, 3) for _ in range(3)])
        self.frame_r = draw_rotation(rng, 0.4)
        self.frame_s = (s, s, s)
        self.frame = transform(self.frame_t, self.frame_r, self.frame_s)
        self.to_sensor = invert(self.frame)
        self.center = f32v([rng.uniform(-1, 1) for _ in range(3)])

    def configure(self, rng: random.Random) -> None:
        self.draw_frame(rng)
        self.size = f32v([rng.uniform(0.6, 3.0) for _ in range(3)])
        if rng.random() < 0.06:
            sizes = list(self.size)
            sizes[rng.randrange(3)] = 0.0
            self.size = tuple(sizes)
        self.enabled = rng.random() < 0.85

        center, size = self.center, self.size
        here = self.draw_position(rng, center, size, rng.random() < 0.5)
        orient = draw_rotation(rng, 0.3)
        self.sends.append(act(0, pose_text(here, orient)))
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.45:
                for _ in range(10):
                    there = self.draw_position(rng, center, size, rng.random() < 0.55)
                    if not self.passes_through(here, there, center, size):
                        break
                here = there
                if rng.random() < 0.5:
                    orient = draw_rotation(rng, 0.2)
                self.sends.append(act(k, pose_text(here, orient)))
            elif pick < 0.52:
                orient = draw_rotation(rng, 0.0)
                self.sends.append(act(k, pose_text(here, orient)))
            elif pick < 0.6:
                self.sends.append(Send(k, "set_enabled", "SFBool", rng.random() < 0.6))
            elif pick < 0.66:
                for _ in range(20):
                    if rng.random() < 0.5 and not self.fixed_center:
                        c2, z2 = f32v([rng.uniform(-1, 1) for _ in range(3)]), size
                    else:
                        c2, z2 = center, f32v([rng.uniform(0.6, 3.0) for _ in range(3)])
                    if any(z == 0.0 for z in z2) or \
                            side(point(self.to_sensor, here), c2, z2) is not None:
                        break
                else:
                    continue
                if c2 != center:
                    center = c2
                    self.sends.append(Send(k, "set_center", "SFVec3f", c2))
                else:
                    size = z2
                    self.sends.append(Send(k, "set_size", "SFVec3f", z2))

    def draw_position(self, rng, center, size, inside: bool):
        """A world position inside or outside the box, clear of its faces."""
        for _ in range(50):
            if inside:
                u = [rng.uniform(-0.9, 0.9) for _ in range(3)]
            else:
                u = [rng.uniform(-2.5, 2.5) for _ in range(3)]
                if max(abs(x) for x in u) < 1.1:
                    continue
            local = tuple(center[i] + u[i] * size[i] / 2 for i in range(3))
            world = f32v(point(self.frame, local))
            if side(point(self.to_sensor, world), center, size) is not None:
                return world
        return f32v(point(self.frame, xm.add(center, (0.0, 0.0, 0.0))))

    def passes_through(self, a, b, center, size) -> bool:
        a_s, b_s = point(self.to_sensor, a), point(self.to_sensor, b)
        if side(a_s, center, size) is not False or side(b_s, center, size) is not False:
            return False
        grown = tuple(z + 2 * FACE_MARGIN for z in size)
        hit = crossing(a_s, b_s, center, grown)
        return hit is not None and hit[0] < 1 and hit[1] > 0

    def xml(self, name: str) -> str:
        attrs = [f'DEF="{name}"']
        if any(self.center):
            attrs.append(attr("center", "SFVec3f", self.center))
        attrs.append(attr("size", "SFVec3f", self.size))
        if not self.enabled:
            attrs.append('enabled="false"')
        frame = transform_attrs(self.frame_t, self.frame_r, self.frame_s)
        return (f'<Group><Viewpoint DEF="{name}_VP" position="0 0 0"/>'
                f'<NavigationInfo DEF="{name}_Nav" type=\'"NONE"\'/>'
                f'<Transform {frame}><ProximitySensor {" ".join(attrs)}/></Transform></Group>')

    # ---- prediction

    def local_pose(self, position, rotation):
        p = point(self.to_sensor, position)
        q = xm.quat_mul(xm.quat_conj(xm.quat(self.frame_r)), xm.quat(rotation))
        return p, quat_rotation(q)

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        dt = 1.0 / clock.fps
        atol = 2e-4 * dt
        enabled, center, size = self.enabled, self.center, self.size
        p.initial["isActive"] = (exact(False), "load")
        active: bool | None = False
        # Without a viewer action the head pose is the identity: the viewer
        # stands at the bound Viewpoint, the world origin.
        pos, ori = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0)
        prev_pos, prev_ori = pos, ori
        sent = [None, None]  # last position and orientation sent, sensor frame
        by_tick = {s.tick: s for s in sends}

        def emit_pose(k, rule, position, rotation, presence="must"):
            p.emit(k, "position_changed", exact(position), rule, presence)
            p.emit(k, "orientation_changed", exact(rotation), rule, presence)
            if presence == "must":
                sent[:] = [position, rotation]
            else:
                sent[:] = [None, None]

        for k in range(clock.ticks):
            t = clock.time(k)
            s = by_tick.get(k)
            moved = False
            was_enabled = enabled
            if s is not None and s.type == "act":
                prev_pos, prev_ori = pos, ori
                pos, ori = parse_pose(s.value)
                moved = True
            elif s is not None:
                fname = s.field[4:]
                p.store(k, fname, exact(s.value), "store")
                if fname == "enabled":
                    enabled = s.value
                elif fname == "center":
                    center = s.value
                else:
                    size = s.value
            here, rot = self.local_pose(pos, ori)
            live = enabled and all(z > 0.0 for z in size)
            inside = side(here, center, size)

            if not live:
                if was_enabled and not enabled and active:
                    p.emit(k, "isActive", exact(False), "disable-exit")
                    p.emit(k, "exitTime", exact(t), "disable-exit")
                    emit_pose(k, "disable-pose", here, rot, MAY)
                elif was_enabled and not enabled and active is None:
                    for name in self.outputs:
                        p.emit(k, name, ANY, "boundary", OPEN)
                    sent[:] = [None, None]
                elif moved:
                    rule = "disabled" if not enabled else "zero-volume"
                    p.emit(k, "isActive", ANY, rule, NEVER)
                    p.emit(k, "position_changed", ANY, rule, NEVER)
                active = False
                continue

            if inside is None:
                for name in self.outputs:
                    p.emit(k, name, ANY, "boundary", OPEN)
                active = None
                sent[:] = [None, None]
                continue
            if active is None:
                p.emit(k, "isActive", exact(inside), "boundary", MAY)
                for name in ("enterTime", "exitTime", "position_changed", "orientation_changed"):
                    p.emit(k, name, ANY, "boundary", OPEN)
                active = inside
                continue

            if k == 0:
                if inside:
                    p.emit(k, "isActive", exact(True), "load")
                    p.emit(k, "enterTime", exact(t, atol=atol), "load")
                    emit_pose(k, "load", here, rot)
                    p.emit(k, "centerOfRotation_changed", ANY, "lookat", NEVER)
                    active = True
                continue

            if not was_enabled and enabled:
                if inside:
                    p.emit(k, "isActive", exact(True), "enable-enter")
                    p.emit(k, "enterTime", exact(t, atol=atol), "enable-enter")
                    emit_pose(k, "enable-enter", here, rot)
                    active = True
                continue

            if not moved:
                if s is not None and s.type != "act" and inside != active:
                    # center or size moved the box across the viewer
                    p.emit(k, "isActive", exact(inside), "region")
                    p.emit(k, "enterTime" if inside else "exitTime", exact(t, atol=atol),
                           "region-time")
                    if inside:
                        emit_pose(k, "region", here, rot)
                    else:
                        self.exit_pose(p, k, sent, (here,), (rot,))
                    active = inside
                continue

            a = point(self.to_sensor, prev_pos)
            b = here
            prev_rot = self.local_pose(prev_pos, prev_ori)[1]
            if not active and inside:
                enter, _ = crossing(a, b, center, size)
                p.emit(k, "isActive", exact(True), "enter")
                p.emit(k, "enterTime", exact(clock.time(k - 1) + max(0.0, enter) * dt, atol=atol),
                       "enter-time")
                emit_pose(k, "enter-pose", here, rot)
                p.emit(k, "centerOfRotation_changed", ANY, "lookat", NEVER)
                active = True
            elif active and not inside:
                _, leave = crossing(a, b, center, size)
                p.emit(k, "isActive", exact(False), "exit")
                p.emit(k, "exitTime", exact(clock.time(k - 1) + min(1.0, leave) * dt, atol=atol),
                       "exit-time")
                out_at = xm.lerp(a, b, min(1.0, leave))
                self.exit_pose(p, k, sent, (here, out_at), (rot, prev_rot))
                active = False
            elif active:
                if pos != prev_pos:
                    p.emit(k, "position_changed", exact(here), "pose")
                    sent[0] = here
                else:
                    p.emit(k, "position_changed", ANY, "per-field", NEVER)
                if not same_rotation(ori, prev_ori):
                    p.emit(k, "orientation_changed", exact(rot), "pose")
                    sent[1] = rot
                else:
                    p.emit(k, "orientation_changed", ANY, "per-field", NEVER)
            else:
                hit = crossing(a, b, center, size)
                if hit is not None and hit[0] < 1 and hit[1] > 0:
                    for name in self.outputs:
                        p.emit(k, name, ANY, "pass-through", OPEN)
        return p

    @staticmethod
    def exit_pose(p, k, sent, positions, rotations):
        """Exit pose outputs: changed ones are due, an unchanged one may repeat.

        After a stretch left open the last value sent is unknown (None)."""
        moved = sent[0] is not None and positions[0] != sent[0]
        turned = sent[1] is not None and not same_rotation(rotations[0], sent[1])
        p.emit(k, "position_changed", one_of(*positions), "exit-pose", "must" if moved else MAY)
        p.emit(k, "orientation_changed", one_of(*rotations), "exit-pose",
               "must" if turned else MAY)
        sent[:] = [None, None]


def corners(center, size):
    return [tuple(center[i] + (size[i] / 2) * (1 if (n >> i) & 1 else -1) for i in range(3))
            for n in range(8)]


class TransformSensor(Model):
    node = "TransformSensor"
    solo = True
    parts = {"Frame": "Transform", "Target": "Transform"}
    outputs = {"isActive": "SFBool", "enterTime": "SFTime", "exitTime": "SFTime",
               "position_changed": "SFVec3f", "orientation_changed": "SFRotation"}
    stored = {"enabled": "SFBool", "center": "SFVec3f", "size": "SFVec3f"}
    covers = ("enabled", "center", "size", "targetObject", "isActive", "enterTime", "exitTime",
              "position_changed", "orientation_changed")
    rules = {
        "load": Rule(
            "22.4.2", "A sensor read from the file with its target inside sends isActive TRUE, "
            "enterTime, position_changed and orientation_changed."),
        "enter": Rule(
            "22.4.2", "When the target enters the box the sensor sends isActive TRUE and "
            "enterTime."),
        "exit": Rule(
            "22.4.2", "When the target leaves the box the sensor sends isActive FALSE and "
            "exitTime."),
        "event-time": Rule(
            "22.4.2", "The target and the sensor's frame move by events, so the target is first "
            "in or out of the region at the timestamp of the event that moved it: enterTime and "
            "exitTime are that tick's time.", "reading"),
        "target-pose": Rule(
            "22.4.2", "The target's position and orientation are those of its own coordinate "
            "system (its origin and axes) in the sensor's coordinate system, not relative to "
            "center (finding TS-REGION-FRAME).", "reading"),
        "enter-pose": Rule(
            "22.4.2", "Entering sends position_changed and orientation_changed."),
        "pose": Rule(
            "22.4.2", "While the target is inside, a change of its position or orientation in "
            "the sensor's coordinate system, by its own motion or the sensor's frame, sends "
            "position_changed or orientation_changed with the new value."),
        "per-field": Rule(
            "22.4.2", "Between entry and exit each pose output is sent only when its own value "
            "changes; a turn of the target about its origin sends no position_changed, a change "
            "of center or size neither.", "reading"),
        "exit-pose": Rule(
            "22.4.2", "Leaving sends the pose outputs whose value changed; an unchanged one may "
            "be sent again.", "reading"),
        "enable-enter": Rule(
            "22.4.2", "Enabling the sensor with its target inside sends isActive TRUE, enterTime "
            "(the current time) and the pose, as for a sensor read from the file.", "reading"),
        "disable-exit": Rule(
            "22.4.2", "Disabling an active sensor sends isActive FALSE and exitTime, the current "
            "time (finding AUD-ENV-2).", "reading"),
        "point-target": Rule(
            "22.4.2", "A target with no geometry is the point at its origin: inside when the "
            "origin is.", "reading"),
        "region": Rule(
            "22.4.2", "A change of center or size that puts the target inside or outside the box "
            "sends isActive and, on entry, the pose.", "reading"),
        "disabled": Rule("22.4.2", "A disabled sensor sends no events."),
        "zero-volume": Rule(
            "22.4.2", "A box with a zero size component cannot generate events."),
        "store": Rule("22.3.1", "enabled, center and size hold the last value received."),
        "disable-pose": Rule(
            "22.4.2", "Whether disabling sends the pose is not stated.", "open"),
        "bounds": Rule(
            "22.4.2", "A Box target partly in the region, or nearer to it than its rotated "
            "bounds, is not compared: the clause does not say which bounds enter.", "open"),
    }

    # ---- generation

    def configure(self, rng: random.Random) -> None:
        s = rng.choice([1.0, 1.0, 0.5, 2.0, xm.f32(rng.uniform(0.5, 2.0))])
        self.frame_t = f32v([rng.uniform(-2, 2) for _ in range(3)])
        self.frame_r = draw_rotation(rng, 0.4)
        self.frame_s = s
        self.holder_t = f32v([rng.uniform(-2, 2) for _ in range(3)])
        self.holder_r = draw_rotation(rng, 0.4)
        self.half = 0.0 if rng.random() < 0.2 else xm.f32(rng.uniform(0.04, 0.15))
        self.center = f32v([rng.uniform(-1, 1) for _ in range(3)])
        self.size = f32v([rng.uniform(1.0, 4.0) for _ in range(3)])
        if rng.random() < 0.05:
            sizes = list(self.size)
            sizes[rng.randrange(3)] = 0.0
            self.size = tuple(sizes)
        self.enabled = rng.random() < 0.85
        state = self.initial_state()
        state["target_t"] = self.draw_target(rng, state, rng.random() < 0.5)
        state["target_r"] = draw_rotation(rng, 0.3)
        self.target_t, self.target_r = state["target_t"], state["target_r"]
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.45:
                t = self.draw_target(rng, state, rng.random() < 0.55)
                state["target_t"] = t
                self.sends.append(Send(k, "Target.set_translation", "SFVec3f", t))
            elif pick < 0.57:
                r = draw_rotation(rng, 0.15)
                state["target_r"] = r
                self.sends.append(Send(k, "Target.set_rotation", "SFRotation", r))
            elif pick < 0.64:
                t = f32v(xm.add(state["frame_t"], [rng.uniform(-1.5, 1.5) for _ in range(3)]))
                state["frame_t"] = t
                self.sends.append(Send(k, "Frame.set_translation", "SFVec3f", t))
            elif pick < 0.70:
                r = draw_rotation(rng, 0.15)
                state["frame_r"] = r
                self.sends.append(Send(k, "Frame.set_rotation", "SFRotation", r))
            elif pick < 0.78:
                self.sends.append(Send(k, "set_enabled", "SFBool", rng.random() < 0.6))
            elif pick < 0.85:
                if rng.random() < 0.5:
                    c = f32v([rng.uniform(-1, 1) for _ in range(3)])
                    state["center"] = c
                    self.sends.append(Send(k, "set_center", "SFVec3f", c))
                else:
                    z = f32v([rng.uniform(1.0, 4.0) for _ in range(3)])
                    state["size"] = z
                    self.sends.append(Send(k, "set_size", "SFVec3f", z))

    def initial_state(self) -> dict:
        return {"frame_t": self.frame_t, "frame_r": self.frame_r, "center": self.center,
                "size": self.size, "target_t": None, "target_r": None}

    def draw_target(self, rng, state, inside: bool):
        """A target translation, in its parent's frame, inside or outside the region."""
        sensor = self.sensor_frame(state)
        holder_inv = invert(transform(self.holder_t, self.holder_r, (1.0, 1.0, 1.0)))
        center, size = state["center"], state["size"]
        for _ in range(30):
            if inside:
                u = [rng.uniform(-0.8, 0.8) for _ in range(3)]
            else:
                u = [rng.uniform(-2.0, 2.0) for _ in range(3)]
                if max(abs(x) for x in u) < 1.2:
                    continue
            local = tuple(center[i] + u[i] * size[i] / 2 for i in range(3))
            t = f32v(point(holder_inv, point(sensor, local)))
            if self.status(dict(state, target_t=t, target_r=(0.0, 0.0, 1.0, 0.0))) is not None:
                return t
        return t

    def xml(self, name: str) -> str:
        attrs = [f'DEF="{name}"']
        if any(self.center):
            attrs.append(attr("center", "SFVec3f", self.center))
        attrs.append(attr("size", "SFVec3f", self.size))
        if not self.enabled:
            attrs.append('enabled="false"')
        shape = (f'<Shape><Box size="{xm.fmt32(2 * self.half)} {xm.fmt32(2 * self.half)} '
                 f'{xm.fmt32(2 * self.half)}"/></Shape>' if self.half else "")
        holder = transform_attrs(self.holder_t, self.holder_r, (1.0, 1.0, 1.0))
        target = transform_attrs(self.target_t, self.target_r, (1.0, 1.0, 1.0))
        frame = transform_attrs(self.frame_t, self.frame_r, (self.frame_s,) * 3)
        return (f'<Group><Transform {holder}><Transform DEF="{name}_Target" {target}>{shape}'
                f'</Transform></Transform><Transform DEF="{name}_Frame" {frame}>'
                f'<TransformSensor {" ".join(attrs)}><Transform USE="{name}_Target" '
                f'containerField="targetObject"/></TransformSensor></Transform></Group>')

    # ---- geometry

    def sensor_frame(self, state):
        return transform(state["frame_t"], state["frame_r"], (self.frame_s,) * 3)

    def target_origin(self, state):
        holder = transform(self.holder_t, self.holder_r, (1.0, 1.0, 1.0))
        return point(holder, state["target_t"])

    def pose(self, state):
        """The target's origin and axes in the sensor's coordinate system."""
        position = point(invert(self.sensor_frame(state)), self.target_origin(state))
        q = xm.quat_mul(xm.quat_conj(xm.quat(state["frame_r"])),
                        xm.quat_mul(xm.quat(self.holder_r), xm.quat(state["target_r"])))
        return position, quat_rotation(q)

    def status(self, state):
        """True inside, False outside, None where bounding conventions could disagree."""
        center, size = state["center"], state["size"]
        frame = self.sensor_frame(state)
        origin = self.target_origin(state)
        here = point(invert(frame), origin)
        if not self.half:
            return side(here, center, size)
        # Every point of the Box lies within r of its centre; a world-aligned box
        # round that sphere, seen in the rotated sensor frame, reaches r * sqrt(3).
        r = self.half * math.sqrt(3)
        reach = r * math.sqrt(3) / self.frame_s + FACE_MARGIN
        gap = min(size[i] / 2 - abs(here[i] - center[i]) for i in range(3))
        if gap > reach:
            return True
        if gap > -reach:
            return None
        # Also clear of the region's world-aligned bounds.
        world = [point(frame, c) for c in corners(center, size)]
        for i in range(3):
            lo, hi = min(c[i] for c in world), max(c[i] for c in world)
            if origin[i] < lo - r - FACE_MARGIN or origin[i] > hi + r + FACE_MARGIN:
                return False
        return None

    # ---- prediction

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        state = self.initial_state()
        state["target_t"], state["target_r"] = self.target_t, self.target_r
        enabled = self.enabled
        p.initial["isActive"] = (exact(False), "load")
        active: bool | None = False
        sent = [None, None]
        by_tick = {s.tick: s for s in sends}
        inside_rule = "point-target" if not self.half else "enter"

        def emit_pose(k, rule, position, rotation):
            p.note("target-pose")
            p.emit(k, "position_changed", exact(position), rule)
            p.note("target-pose")
            p.emit(k, "orientation_changed", exact(rotation), rule)
            sent[:] = [position, rotation]

        def edge(k, now_inside, rule):
            if not self.half:
                p.note("point-target")
            p.emit(k, "isActive", exact(now_inside), rule)
            p.emit(k, "enterTime" if now_inside else "exitTime", exact(clock.time(k)),
                   "event-time")

        here, rot = self.pose(state)
        for k in range(clock.ticks):
            s = by_tick.get(k)
            was_enabled = enabled
            moved = region = False
            old_pose = here, rot
            if s is not None:
                sub, _, fname = s.field.rpartition(".")
                if sub == "Target":
                    state["target_t" if fname == "set_translation" else "target_r"] = s.value
                    moved = True
                elif sub == "Frame":
                    state["frame_t" if fname == "set_translation" else "frame_r"] = s.value
                    moved = True
                else:
                    fname = s.field[4:]
                    p.store(k, fname, exact(s.value), "store")
                    if fname == "enabled":
                        enabled = s.value
                    else:
                        state[fname] = s.value
                        region = True
            if moved:
                here, rot = self.pose(state)
            live = enabled and all(z > 0.0 for z in state["size"])
            inside = self.status(state)

            if not live:
                if was_enabled and not enabled and active:
                    p.emit(k, "isActive", exact(False), "disable-exit")
                    p.emit(k, "exitTime", exact(clock.time(k)), "disable-exit")
                    p.emit(k, "position_changed", exact(here), "disable-pose", MAY)
                    p.emit(k, "orientation_changed", exact(rot), "disable-pose", MAY)
                elif was_enabled and not enabled and active is None:
                    for name in self.outputs:
                        p.emit(k, name, ANY, "bounds", OPEN)
                elif s is not None or k == 0:
                    rule = "disabled" if not enabled else "zero-volume"
                    p.emit(k, "isActive", ANY, rule, NEVER)
                    p.emit(k, "position_changed", ANY, rule, NEVER)
                active = False
                sent[:] = [None, None]
                continue

            if inside is None:
                for name in self.outputs:
                    p.emit(k, name, ANY, "bounds", OPEN)
                active = None
                sent[:] = [None, None]
                continue
            if active is None:
                p.emit(k, "isActive", exact(inside), "bounds", MAY)
                for name in ("enterTime", "exitTime", "position_changed", "orientation_changed"):
                    p.emit(k, name, ANY, "bounds", OPEN)
                active = inside
                continue

            if k == 0:
                if inside:
                    edge(k, True, "load")
                    emit_pose(k, "load", here, rot)
                    active = True
                continue
            if not was_enabled and enabled:
                if inside:
                    edge(k, True, "enable-enter")
                    emit_pose(k, "enable-enter", here, rot)
                    active = True
                continue

            if inside and not active:
                edge(k, True, "region" if region else inside_rule)
                emit_pose(k, "region" if region else "enter-pose", here, rot)
                active = True
            elif active and not inside:
                edge(k, False, "region" if region else "exit")
                # After a stretch left open the last value sent is unknown (None).
                changed_p = sent[0] is not None and here != sent[0]
                changed_r = sent[1] is not None and not same_rotation(rot, sent[1])
                p.note("target-pose")
                p.emit(k, "position_changed", exact(here), "exit-pose",
                       "must" if changed_p else MAY)
                p.note("target-pose")
                p.emit(k, "orientation_changed", exact(rot), "exit-pose",
                       "must" if changed_r else MAY)
                sent[:] = [None, None]
                active = False
            elif active and (moved or region):
                if here != old_pose[0]:
                    p.note("target-pose")
                    p.emit(k, "position_changed", exact(here), "pose")
                    sent[0] = here
                else:
                    p.emit(k, "position_changed", ANY, "per-field", NEVER)
                if not same_rotation(rot, old_pose[1]):
                    p.note("target-pose")
                    p.emit(k, "orientation_changed", exact(rot), "pose")
                    sent[1] = rot
                else:
                    p.emit(k, "orientation_changed", ANY, "per-field", NEVER)
        return p


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def looking_along(direction, roll: float):
    """A rotation that turns the view direction -Z onto `direction`, then rolls about it."""
    d = xm.normalize(direction)
    axis = cross((0.0, 0.0, -1.0), d)
    n = xm.norm(axis)
    angle = math.acos(max(-1.0, min(1.0, -d[2])))
    q = xm.quat((1.0, 0.0, 0.0, math.pi) if n < 1e-9 and d[2] > 0 else
                ((0.0, 0.0, 1.0, 0.0) if n < 1e-9 else (*xm.scale(axis, 1 / n), angle)))
    q = xm.quat_mul(q, xm.quat((0.0, 0.0, 1.0, roll)))
    return f32v(quat_rotation(q))


class VisibilitySensor(Model):
    node = "VisibilitySensor"
    solo = True
    parts = {"VP": "Viewpoint", "Nav": "NavigationInfo"}
    outputs = {"isActive": "SFBool", "enterTime": "SFTime", "exitTime": "SFTime"}
    stored = {"enabled": "SFBool", "center": "SFVec3f", "size": "SFVec3f"}
    covers = ("enabled", "center", "size", "isActive", "enterTime", "exitTime")
    FOV = 0.785398           # Viewpoint fieldOfView default
    NEAR = 0.125             # half the default avatarSize[0]
    rules = {
        "load": Rule(
            "22.4.3", "A sensor read from the file whose box is visible sends isActive TRUE and "
            "enterTime, the time of the first tick."),
        "visible": Rule(
            "22.4.3", "isActive becomes TRUE, with enterTime the current time, when part of the "
            "box comes into the rendered view: here its centre is well inside the view "
            "volume."),
        "behind": Rule(
            "22.4.3", "isActive becomes FALSE, with exitTime the current time, when the box "
            "leaves the view: here it lies wholly behind the viewer. The clause lets a browser "
            "err towards TRUE; this reading takes a box behind the viewer as unseen.",
            "reading"),
        "enable-enter": Rule(
            "22.4.3", "Enabling the sensor with its box visible sends isActive TRUE and enterTime, "
            "the current time.", "reading"),
        "disable-exit": Rule(
            "22.4.3", "Disabling an active sensor sends isActive FALSE and exitTime, the current "
            "time (finding AUD-ENV-2).", "reading"),
        "flat": Rule(
            "22.4.3", "A box with a zero size component is a rectangle, a line or a point, and is "
            "visible when that is in view. Only 22.4.1 and 22.4.2 rule out a zero volume, though "
            "22.3.1 calls a sensor of the default size 0 0 0 essentially disabled.", "reading"),
        "disabled": Rule("22.4.3", "A disabled sensor sends no events."),
        "store": Rule("22.3.1", "enabled, center and size hold the last value received."),
        "frustum": Rule(
            "22.4.3", "A box neither well inside the view volume nor wholly behind the viewer "
            "is not compared: the view volume's width depends on the host's aspect ratio.",
            "open"),
    }

    def configure(self, rng: random.Random) -> None:
        s = rng.choice([1.0, 1.0, 0.5, 2.0])
        self.frame_t = f32v([rng.uniform(-1, 1) for _ in range(3)])
        self.frame_r = draw_rotation(rng, 0.4)
        self.frame_s = s
        self.center = f32v([rng.uniform(-0.5, 0.5) for _ in range(3)])
        self.size = f32v([rng.uniform(0.2, 1.0) / s for _ in range(3)])
        if rng.random() < 0.15:
            self.size = self.flatten(rng, self.size)
        self.enabled = rng.random() < 0.85
        center = self.center
        self.sends.append(act(0, self.draw_view(rng, center)))
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.6:
                self.sends.append(act(k, self.draw_view(rng, center)))
            elif pick < 0.7:
                self.sends.append(Send(k, "set_enabled", "SFBool", rng.random() < 0.6))
            elif pick < 0.78:
                if rng.random() < 0.5:
                    center = f32v([rng.uniform(-0.5, 0.5) for _ in range(3)])
                    self.sends.append(Send(k, "set_center", "SFVec3f", center))
                else:
                    size = f32v([rng.uniform(0.2, 1.0) / s for _ in range(3)])
                    if rng.random() < 0.25:
                        size = self.flatten(rng, size)
                    self.sends.append(Send(k, "set_size", "SFVec3f", size))

    @staticmethod
    def flatten(rng, size):
        """The size with one, two or all three components zero."""
        zero = rng.sample(range(3), rng.randint(1, 3))
        return tuple(0.0 if axis in zero else v for axis, v in enumerate(size))

    def draw_view(self, rng, center) -> str:
        """A viewer pose a few metres from the box, looking at it or away from it."""
        target = point(self.frame_matrix(), center)
        for _ in range(20):
            eye = xm.add(target, xm.scale(xm.normalize(
                [rng.uniform(-1, 1) for _ in range(3)]), rng.uniform(3.0, 6.0)))
            if xm.norm(eye) < 8:
                break
        eye = f32v(eye)
        look = xm.sub(target, eye)
        mode = rng.random()
        if mode < 0.45:
            spread = rng.uniform(0, 0.6 * self.FOV / 2)
        elif mode < 0.85:
            spread = math.pi - rng.uniform(0, 0.8)
        else:
            spread = rng.uniform(0, math.pi)
        # Tip the direction to the box by `spread` about a random perpendicular.
        perp = xm.normalize(cross(look, [rng.uniform(-1, 1) for _ in range(3)]))
        q = xm.quat((*perp, spread))
        direction = xm.rotate(q, look)
        return pose_text(eye, looking_along(direction, rng.uniform(-math.pi, math.pi)))

    def frame_matrix(self):
        return transform(self.frame_t, self.frame_r, (self.frame_s,) * 3)

    def xml(self, name: str) -> str:
        attrs = [f'DEF="{name}"']
        if any(self.center):
            attrs.append(attr("center", "SFVec3f", self.center))
        attrs.append(attr("size", "SFVec3f", self.size))
        if not self.enabled:
            attrs.append('enabled="false"')
        frame = transform_attrs(self.frame_t, self.frame_r, (self.frame_s,) * 3)
        return (f'<Group><Viewpoint DEF="{name}_VP" position="0 0 0"/>'
                f'<NavigationInfo DEF="{name}_Nav" type=\'"NONE"\'/>'
                f'<Transform {frame}><VisibilitySensor {" ".join(attrs)}/></Transform></Group>')

    def seen(self, eye, rotation, center, size):
        """True visible, False wholly behind the viewer, None undecided."""
        inv = xm.quat_conj(xm.quat(rotation))
        frame = self.frame_matrix()
        c = xm.rotate(inv, xm.sub(point(frame, center), eye))
        radius = self.frame_s * xm.norm(size) / 2
        if -c[2] > self.NEAR + radius + 0.05:
            off = math.atan2(math.hypot(c[0], c[1]), -c[2])
            if off < 0.8 * self.FOV / 2:
                return True
        zs = [xm.rotate(inv, xm.sub(point(frame, k), eye))[2] for k in corners(center, size)]
        if min(zs) > 0.05:
            return False
        return None

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        enabled, center, size = self.enabled, self.center, self.size
        eye, rot = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0)
        p.initial["isActive"] = (exact(False), "load")
        active: bool | None = False
        by_tick = {s.tick: s for s in sends}
        for k in range(clock.ticks):
            t = clock.time(k)
            s = by_tick.get(k)
            was_enabled = enabled
            if s is not None and s.type == "act":
                eye, rot = parse_pose(s.value)
            elif s is not None:
                fname = s.field[4:]
                p.store(k, fname, exact(s.value), "store")
                if fname == "enabled":
                    enabled = s.value
                elif fname == "center":
                    center = s.value
                else:
                    size = s.value
            if not enabled:
                if was_enabled and active:
                    p.emit(k, "isActive", exact(False), "disable-exit")
                    p.emit(k, "exitTime", exact(t), "disable-exit")
                elif was_enabled and active is None:
                    for name in self.outputs:
                        p.emit(k, name, ANY, "frustum", OPEN)
                elif s is not None or k == 0:
                    p.emit(k, "isActive", ANY, "disabled", NEVER)
                active = False
                continue
            view = self.seen(eye, rot, center, size)
            if view is None:
                for name in self.outputs:
                    p.emit(k, name, ANY, "frustum", OPEN)
                active = None
                continue
            if active is None:
                p.emit(k, "isActive", exact(view), "frustum", MAY)
                p.emit(k, "enterTime" if view else "exitTime", ANY, "frustum", OPEN)
                active = view
                continue
            if view != active:
                if view and 0.0 in size:
                    rule = "flat"
                elif k == 0:
                    rule = "load"
                elif not was_enabled:
                    rule = "enable-enter"
                else:
                    rule = "visible" if view else "behind"
                p.emit(k, "isActive", exact(view), rule)
                p.emit(k, "enterTime" if view else "exitTime", exact(t), rule)
                active = view
        return p


MODELS = [ProximitySensor, TransformSensor, VisibilitySensor]
