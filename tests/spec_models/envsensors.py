"""Environmental sensors (ISO/IEC 19775-1 clause 22), read from the clause.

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
from .pointing import attr, draw_rotation, f32v, invert, point, transform, transform_attrs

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
            "enters or leaves at the time of the change: there is no motion to interpolate.",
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

    def configure(self, rng: random.Random) -> None:
        s = rng.choice([1.0, 1.0, 0.5, 2.0, xm.f32(rng.uniform(0.5, 2.0))])
        self.frame_t = f32v([rng.uniform(-3, 3) for _ in range(3)])
        self.frame_r = draw_rotation(rng, 0.4)
        self.frame_s = (s, s, s)
        self.frame = transform(self.frame_t, self.frame_r, self.frame_s)
        self.to_sensor = invert(self.frame)
        self.center = f32v([rng.uniform(-1, 1) for _ in range(3)])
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
                    if rng.random() < 0.5:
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
        """Exit pose outputs: changed ones are due, an unchanged one may repeat."""
        moved = sent[0] is None or positions[0] != sent[0]
        turned = sent[1] is None or not same_rotation(rotations[0], sent[1])
        p.emit(k, "position_changed", one_of(*positions), "exit-pose", "must" if moved else MAY)
        p.emit(k, "orientation_changed", one_of(*rotations), "exit-pose",
               "must" if turned else MAY)
        sent[:] = [None, None]


MODELS = [ProximitySensor]
