"""Particle effects from ISO/IEC 19775-1 clause 40.

The model predicts state transitions, sample supports and limits. It varies
the elapsed time and authored fields without choosing a random generator,
birth rate, or physics integrator. The explosion supplies a single cohort
with zero lifetime variation, so deleting live particles cannot be mistaken
for a different steady-emitter scheduling choice.
"""

from __future__ import annotations

import colorsys
import random

from . import x3dmath as xm
from .framework import ANY, MAY, MUST, OPEN, FrameCheck, Model, Prediction, Rule, Send, act, encode, exact

TOL = 2e-5
EMITTERS = {
    "Point": "PointEmitter",
    "Cone": "ConeEmitter",
    "Burst": "ExplosionEmitter",
    "Surface": "SurfaceEmitter",
    "Volume": "VolumeEmitter",
    "Force": "PointEmitter",
    "Massless": "PointEmitter",
    "Wind": "PointEmitter",
    "Bounds": "PointEmitter",
}


def particle_info(item: dict) -> dict:
    return item.get("particles", {})


def count(item: dict) -> int:
    return particle_info(item).get("count", 0)


def speed(item: dict) -> float:
    return particle_info(item)["maxSpeed"]


def axis_is_constant(item: dict, axis: int, value: float) -> bool:
    p = particle_info(item)
    return all(abs(p[side][axis] - value) <= TOL for side in ("boundsMin", "boundsMax"))


def ramp(age: float, key: float) -> tuple[float, float, float, float]:
    """Red to green, via yellow, with the green endpoint held."""
    return (*colorsys.hsv_to_rgb(min(1.0, max(0.0, age / key)) / 3.0, 1.0, 1.0), 1.0)


def near(a: tuple | list, b: tuple | list) -> bool:
    return len(a) == len(b) and all(abs(x - y) <= TOL for x, y in zip(a, b))


def populated(check):
    """No position or velocity is required when a steady emitter has no sample."""
    return lambda item: check(item) if count(item) else None


class Particles(Model):
    node, root = "ParticleSystem", "Group"
    parts = {
        **{name: "ParticleSystem" for name in ("Idle", *EMITTERS)},
        **{name + "Emitter": kind for name, kind in EMITTERS.items()},
        "Gravity": "ForcePhysicsModel",
        "ZeroMassGravity": "ForcePhysicsModel",
        "Air": "WindPhysicsModel",
        "Wall": "BoundedPhysicsModel",
        "Ramp": "Color",
    }
    outputs = {f"{part}.isActive": "SFBool" for part in ("Point", "Burst", "Idle")}
    stored = outputs
    covers = (
        *outputs, "Point.enabled", "Point.createParticles", "Point.maxParticles",
        "Point.particleLifetime", "Point.lifetimeVariation", "Point.emitter", "Force.physics",
        "PointEmitter.on", "PointEmitter.position", "PointEmitter.direction",
        "PointEmitter.speed", "PointEmitter.variation",
        "ConeEmitter.position", "ConeEmitter.direction", "ConeEmitter.angle", "ConeEmitter.speed",
        "BurstEmitter.on", "BurstEmitter.position", "BurstEmitter.speed",
        "Burst.maxParticles", "Burst.particleLifetime", "Burst.lifetimeVariation",
        "Burst.enabled", "Burst.createParticles", "Burst.color", "Burst.colorKey", "Ramp.color",
        "SurfaceEmitter.surface", "SurfaceEmitter.speed",
        "VolumeEmitter.coord", "VolumeEmitter.coordIndex", "VolumeEmitter.internal",
        "ForceEmitter.mass", "MasslessEmitter.mass", "Gravity.force", "ZeroMassGravity.force",
        "Air.direction", "Air.speed", "Air.gustiness", "Air.turbulence",
        "WindEmitter.surfaceArea", "Wall.geometry",
    )
    ticks = 24
    clocks = [(8, 0.0), (16, 0.0), (8, 3.0), (16, 1024.0)]
    feed_ticks = (0, 1, 2, 3, 5, 7, 9, 10, 11, 13, 15, 18, 20, 23)
    mesh_ticks = (2, 4, 5, 7, 13, 15)
    rules = {
        "missing-emitter": Rule("40.4.5", "A system with no emitter never becomes active."),
        "enabled": Rule("40.4.5", "Enabling at a timestamp restarts emission and disabling "
                        "clears particles and sets isActive FALSE."),
        "keep-live": Rule("40.4.5", "createParticles FALSE keeps the system active and "
                          "allows existing particles to finish their lives."),
        "emitter-off": Rule("40.3.1", "Switching the emitter off keeps existing particles "
                            "and prevents further emission."),
        "max-particles": Rule("40.4.5", "The particle count cannot exceed maxParticles."),
        "lifetime": Rule("40.4.5", "With zero lifetime variation a particle expires after "
                         "its authored lifetime."),
        "burst-finished": Rule("40.4.5", "An explosion stops running after its particles expire."),
        "burst-expiry-tick": Rule("40.4.5", "The observation frame for expiry at the lifetime "
                                  "boundary is left open.", "open"),
        "burst": Rule("40.4.3", "An explosion produces all available particles at the "
                      "initial time from its point source."),
        "point-motion": Rule("40.4.6", "With no physics and zero variation PointEmitter "
                             "particles move along the authored ray at the authored speed."),
        "cone-motion": Rule("40.4.2", "On a zero-angle cone, all particles leave the point "
                            "in the authored direction."),
        "surface-location": Rule("40.4.8", "SurfaceEmitter chooses initial positions "
                                 "on the source geometry."),
        "volume-location": Rule("40.4.9", "Internal VolumeEmitter births are inside "
                                "or on the source volume."),
        "mass-zero": Rule("40.4.4", "ForcePhysicsModel has no effect on zero-mass particles."),
        "constant-force": Rule("40.4.4", "With positive mass a nonzero constant force "
                               "starts particles moving in its direction."),
        "wind": Rule("40.4.10", "Wind without turbulence acts along its direction and "
                     "does not accelerate a particle past the wind speed."),
        "wind-pressure": Rule("40.4.10", "The constant pressure times area divided by mass "
                              "gives the acceleration until the wind speed is reached"
                              " (finding PARTICLE-MODEL-READINGS).", "reading"),
        "bounded": Rule("40.4.1", "A particle starting inside the authored closed bounds "
                        "reflects when it touches the surface and remains inside."),
        "ramp": Rule("40.4.5", "Particle age is in seconds and colours interpolate "
                     "between keys in HSV space."),
        "ramp-tail": Rule("40.2.3", "After the last paired key the particle keeps "
                          "that colour until it dies."),
        "burst-clock": Rule("40.2.5", "The first observed frame at an enable input "
                            "contains the new explosion cohort"
                            " (finding PARTICLE-MODEL-READINGS).", "reading"),
        "steady-timing": Rule("40.4.5", "The exact frame of a steady emission and "
                              "its particle count are left open.", "open"),
        "off-activity": Rule("40.3.1", "The emitter's on field does not specify "
                             "the system's isActive event timing after particles drain.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        self.capacity = rng.randint(3, 7)
        self.origin = tuple(rng.choice((-2.0, -0.5, 0.5, 2.0)) for _ in range(3))
        self.speed = rng.choice((1.0, 1.5, 2.0))
        self.wind = rng.choice((0.5, 1.0, 2.0))
        self.life = 6 / self.clock.fps
        self.key = 3 / self.clock.fps
        self.stop = rng.choice(("Point.set_createParticles", "PointEmitter.set_on"))
        self.pause = rng.choice((None, "Burst.set_createParticles", "BurstEmitter.set_on"))
        self.sends = [
            Send(1, "Burst.set_enabled", "SFBool", True),
            Send(4, self.stop, "SFBool", False),
            Send(10, "Point.set_enabled", "SFBool", False),
            Send(11, self.stop, "SFBool", True),
            Send(12, "Burst.set_enabled", "SFBool", False),
            Send(13, "Point.set_enabled", "SFBool", True),
            Send(13, "Burst.set_enabled", "SFBool", True),
            Send(16, "Point.set_enabled", "SFBool", False),
        ]
        if self.pause:
            self.sends += [Send(2, self.pause, "SFBool", False), Send(11, self.pause, "SFBool", True)]

    def xml(self, name: str) -> str:
        pos = encode("SFVec3f", self.origin)
        triangle = '<TriangleSet containerField="surface"><Coordinate point="0 0 0 1 0 0 0 1 0"/></TriangleSet>'
        tetrahedron = '<Coordinate point="0 0 0 1 0 0 0 1 0 0 0 1"/>'
        emitters = {
            "Point": (f'position="{pos}" direction="1 0 0" speed="{self.speed}"', ""),
            "Cone": (f'position="{pos}" direction="0 1 0" angle="0" speed="{self.speed}"', ""),
            "Burst": (f'position="{pos}" speed="0"', ""),
            "Surface": ('speed="0"', triangle),
            "Volume": ('internal="true" speed="0" coordIndex="0 2 1 -1 0 1 3 -1 1 2 3 -1 2 0 3 -1"',
                       tetrahedron),
            "Force": ('mass="2" speed="0"', ""),
            "Massless": (f'mass="0" speed="{self.speed}" direction="1 0 0"', ""),
            "Wind": ('mass="1" speed="0" surfaceArea="1"', ""),
            "Bounds": ('speed="4" direction="0 0 1"', ""),
        }
        physics = {
            "Force": f'<ForcePhysicsModel DEF="{name}_Gravity" force="4 0 0"/>',
            "Massless": f'<ForcePhysicsModel DEF="{name}_ZeroMassGravity" force="0 4 0"/>',
            "Wind": (f'<WindPhysicsModel DEF="{name}_Air" direction="1 0 0" '
                     f'speed="{self.wind}" gustiness="0" turbulence="0"/>'),
            "Bounds": (f'<BoundedPhysicsModel DEF="{name}_Wall">'
                       '<Box containerField="geometry" size="0.5 0.5 0.5"/></BoundedPhysicsModel>'),
        }
        parts = [f'<ParticleSystem DEF="{name}_Idle"/>']
        for part, kind in EMITTERS.items():
            attrs, body = emitters[part]
            emitter = f'<{kind} DEF="{name}_{part}Emitter" variation="0" {attrs}>{body}</{kind}>'
            extra = ""
            options = ""
            if part == "Burst":
                options = f' enabled="false" colorKey="0 {self.key} {self.life}"'
                extra = f'<Color DEF="{name}_Ramp" containerField="color" color="1 0 0 0 1 0"/>'
            parts.append(f'<ParticleSystem DEF="{name}_{part}" geometryType="POINT" '
                         f'particleLifetime="{self.life}" lifetimeVariation="0" '
                         f'maxParticles="{self.capacity}"{options}>'
                         f'{emitter}{physics.get(part, "")}{extra}</ParticleSystem>')
        return f'<Group DEF="{name}">' + "".join(parts) + "</Group>"

    def color_at_age(self, item: dict, tail: bool) -> bool | None:
        particles = particle_info(item)
        if "ages" not in particles:
            return None
        ages, colors = particles["ages"], particles["colors"]
        selected = [(age, colors[i * 4:i * 4 + 4]) for i, age in enumerate(ages)
                    if (age >= self.key) == tail]
        return all(near(rgb, ramp(age, self.key)) for age, rgb in selected) if selected else None

    def lifetimes(self, item: dict) -> bool | None:
        durations = particle_info(item).get("lifetimes", ())
        return all(abs(duration - self.life) <= TOL for duration in durations) if durations else None

    @staticmethod
    def simplex(item: dict, planar: bool = False) -> bool | None:
        positions = particle_info(item).get("positions", ())
        samples = (positions[i:i + 3] for i in range(0, len(positions), 3))
        return all(min(q) >= -TOL and sum(q) <= 1 + TOL and (not planar or abs(q[2]) <= TOL)
                   for q in samples) if positions else None

    @staticmethod
    def accelerates(item: dict, acceleration: float, limit: float | None = None) -> bool | None:
        state = particle_info(item)
        ages, vel = state.get("ages", ()), state.get("velocities", ())
        if not ages:
            return None
        for i, age in enumerate(ages):
            want = acceleration * age
            if limit is not None:
                want = min(want, limit)
            if not near(vel[i * 3:i * 3 + 3], (want, 0.0, 0.0)):
                return False
        return True

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        point, burst, stop_time, burst_start = True, False, None, None
        pause = None
        create_paused = False
        p.emit(0, "Point.isActive", exact(True), "enabled", MAY)
        p.emit(0, "Idle.isActive", exact(False), "missing-emitter", MAY)
        p.emit(0, "Burst.isActive", exact(False), "enabled", MAY)
        for tick in range(self.clock.ticks):
            p.store(tick, "Idle.isActive", exact(False), "missing-emitter")
            for s in (s for s in sends if s.tick == tick):
                if s.field == self.stop:
                    stop_time = None if s.value else tick
                if s.field == self.pause:
                    pause = None if s.value else tick
                    create_paused = not s.value and self.pause == "Burst.set_createParticles"
                if s.field == "Point.set_enabled" and s.value != point:
                    point = s.value
                    p.emit(tick, "Point.isActive", exact(point), "enabled",
                           MAY if not point and stop_time is not None and self.stop.endswith("set_on")
                           else MUST)
                if s.field == "Burst.set_enabled":
                    if s.value and not burst:
                        burst_start = tick
                        p.emit(tick, "Burst.isActive", exact(True), "enabled")
                    if not s.value and burst:
                        p.emit(tick, "Burst.isActive", exact(False), "enabled", MAY)
                    p.store(tick, "Burst.isActive", exact(s.value), "enabled")
                    burst = s.value
            if point and stop_time is not None:
                if self.stop == "Point.set_createParticles":
                    p.store(tick, "Point.isActive", exact(True), "keep-live")
                elif tick not in {s.tick for s in sends if s.field == "Point.set_enabled"}:
                    p.emit(tick, "Point.isActive", ANY, "off-activity", OPEN)
            age = None if burst_start is None else tick - burst_start
            if burst and age is not None and age >= 6:
                if create_paused:
                    p.store(tick, "Burst.isActive", exact(True), "keep-live")
                elif age <= 7 or tick == 11:
                    p.emit(tick, "Burst.isActive", ANY, "burst-expiry-tick", OPEN)
                else:
                    p.store(tick, "Burst.isActive", exact(False), "burst-finished")
            if tick in self.feed_ticks:
                self.feed_checks(p, tick, point, stop_time, burst, age, pause)
            if tick in self.mesh_ticks:
                p.frames.setdefault(tick, []).extend([
                    FrameCheck("Burst", "ramp", "HSV ramp at particle age in seconds",
                               lambda item: self.color_at_age(item, False), "mesh"),
                    FrameCheck("Burst", "ramp-tail", "last paired ramp colour is held",
                               lambda item: self.color_at_age(item, True), "mesh"),
                    FrameCheck("Burst", "lifetime", "each lifetime equals the authored duration",
                               self.lifetimes, "mesh"),
                    FrameCheck("Surface", "surface-location", "positions lie on the source triangle",
                               lambda item: self.simplex(item, planar=True), "mesh"),
                    FrameCheck("Volume", "volume-location", "positions lie inside the tetrahedron",
                               self.simplex, "mesh"),
                    FrameCheck("Force", "constant-force", "velocity follows a = F/m",
                               lambda item: self.accelerates(item, 2.0), "mesh"),
                    FrameCheck("Wind", "wind-pressure", "velocity follows the capped wind acceleration",
                               lambda item: self.accelerates(item, 0.64615 * self.wind ** 2,
                                                             self.wind), "mesh"),
                ])
        return p

    def feed_checks(self, pred, tick, point, stop_time, burst, age, pause) -> None:
        checks = pred.frames.setdefault(tick, [])
        def add(item, rule, expected, want):
            checks.append(FrameCheck(item, rule, expected, want))

        for part in EMITTERS:
            add(part, "max-particles", f"count <= {self.capacity}",
                lambda item: 0 <= count(item) <= self.capacity)
        if not point:
            add("Point", "enabled", "disabled system has no particles", lambda item: not count(item))
        elif stop_time is not None and tick - stop_time >= 6:
            rule = "emitter-off" if self.stop == "PointEmitter.set_on" else "keep-live"
            add("Point", rule, "no births after stopping and all previous lifetimes ended",
                lambda item: not count(item))
        else:
            add("Point", "steady-timing", "birth schedule is unspecified", lambda item: None)
        if not burst:
            add("Burst", "enabled", "disabled system has no particles", lambda item: not count(item))
        elif age == 0:
            add("Burst", "burst-clock", "all available particles born",
                lambda item: count(item) == self.capacity)
        elif age is not None and age < 6:
            rule = "burst" if pause is None else (
                "emitter-off" if self.pause == "BurstEmitter.set_on" else "keep-live")
            add("Burst", rule, "all particles live until their shared lifetime ends",
                lambda item: count(item) == self.capacity)
        elif age is not None and age > 6:
            add("Burst", "lifetime", "the whole burst has expired without respawning",
                lambda item: not count(item))
        add("Burst", "burst", "zero-speed burst stays at the source",
            populated(lambda item: all(axis_is_constant(item, i, v)
                                       for i, v in enumerate(self.origin))))
        for part, axis in (("Point", 0), ("Cone", 1)):
            rule = "point-motion" if part == "Point" else "cone-motion"
            add(part, rule, "particles follow the emission ray at authored speed",
                populated(lambda item, axis=axis: self.on_ray(item, axis)))
        add("Surface", "surface-location", "births lie on the triangular surface",
            populated(lambda item: axis_is_constant(item, 2, 0.0) and self.within_unit_box(item)))
        add("Volume", "volume-location", "births are in the emitter volume",
            populated(self.within_unit_box))
        for part, rule, bound in (("Force", "constant-force", None), ("Wind", "wind", self.wind)):
            add(part, rule, "particles move along +X within the speed limit",
                populated(lambda item, bound=bound: self.driven(item, bound)))
        add("Massless", "mass-zero", "force leaves speed and transverse position unchanged",
            populated(lambda item: abs(speed(item) - self.speed) <= TOL
                      and axis_is_constant(item, 1, 0.0) and axis_is_constant(item, 2, 0.0)))
        add("Bounds", "bounded", "particles stay inside the closed box",
            populated(lambda item: all(abs(v) <= 0.25 + TOL for side in ("boundsMin", "boundsMax")
                                       for v in particle_info(item)[side])))

    def on_ray(self, item: dict, axis: int) -> bool:
        return (abs(speed(item) - self.speed) <= TOL
                and all(axis_is_constant(item, i, self.origin[i]) for i in range(3) if i != axis)
                and particle_info(item)["boundsMin"][axis] >= self.origin[axis] - TOL)

    def driven(self, item: dict, limit: float | None) -> bool:
        v = speed(item)
        return (axis_is_constant(item, 1, 0.0) and axis_is_constant(item, 2, 0.0)
                and particle_info(item)["boundsMin"][0] >= -TOL
                and (limit is None or v <= limit + TOL)
                and (particle_info(item)["maxAge"] <= 1 / self.clock.fps or v > 0))

    @staticmethod
    def within_unit_box(item: dict) -> bool:
        p = particle_info(item)
        return all(v >= -TOL for v in p["boundsMin"]) and all(v <= 1 + TOL for v in p["boundsMax"])


def off_segment(q, a, b) -> float:
    """The distance from q to the segment from a to b."""
    along = xm.sub(b, a)
    s = xm.dot(xm.sub(q, a), along) / xm.dot(along, along)
    return xm.norm(xm.sub(q, xm.lerp(a, b, min(1.0, max(0.0, s)))))


class PolylineParticles(Model):
    """Births along two polylines, and from a PolylineEmitter without coordinates."""

    node, root = "PolylineEmitter", "Group"
    parts = {"Line": "ParticleSystem", "Bare": "ParticleSystem",
             "LineEmitter": "PolylineEmitter", "BareEmitter": "PolylineEmitter"}
    covers = ("LineEmitter.coord", "LineEmitter.coordIndex", "LineEmitter.set_coordIndex",
              "LineEmitter.direction",
              "LineEmitter.speed", "BareEmitter.coord")
    rules = {
        "on-line": Rule("40.4.7", "Each particle starts on a segment between consecutive indices "
                        "of one polyline, and -1 ends a polyline."),
        "spread": Rule("40.4.7", "The start is a random point along the line, so many births "
                       "leave no segment out.", "reading"),
        "velocity": Rule("40.4.7", "With zero variation every particle leaves in the emitter's "
                         "direction at its speed."),
        "set-index": Rule("40.4.7", "The indices of a set_coordIndex event take the place of the "
                          "authored ones."),
        "no-coord": Rule("40.4.7", "Without coordinates the emitter is a point source at the "
                         "local origin."),
    }
    ticks = 18
    clocks = [(8, 0.0), (16, 0.0), (8, 3.0)]
    mesh_ticks = (4, 17)
    DIRECTIONS = ((1.0, 0.0, 0.0), (0.0, -2.0, 0.0), (0.0, 0.6, 0.8), (-3.0, 0.0, 4.0))

    def configure(self, rng: random.Random) -> None:
        # The points step to the right, so no segment is short and none meets another's end.
        n = rng.randint(4, 6)
        self.points = [(2.0 * i, float(rng.randint(-3, 3)), float(rng.randint(-3, 3)))
                       for i in range(n)]
        order = list(range(n))
        if rng.random() < 0.5:
            order.reverse()
        cut = rng.randint(2, n - 2)
        self.lines = (order[:cut], order[cut:])
        self.closed = rng.random() < 0.5        # whether -1 also follows the last index
        self.authored = [i for line in self.lines for i in (*line, -1)][:None if self.closed else -1]
        if rng.random() < 0.5:                  # the real polylines arrive before any birth
            self.sends = [Send(0, "LineEmitter.set_coordIndex", "MFInt32", self.authored)]
            self.authored = [0, n - 1]
        self.direction = rng.choice(self.DIRECTIONS)
        self.speed = rng.choice((0.0, 1.0, 2.5))
        self.velocity = xm.scale(xm.normalize(self.direction), self.speed)
        self.segments = [(self.points[a], self.points[b]) for line in self.lines
                         for a, b in zip(line, line[1:])]

    def xml(self, name: str) -> str:
        index = encode("MFInt32", self.authored)
        coord = f'<Coordinate point="{encode("MFVec3f", self.points)}"/>'
        parts = []
        for part, attrs, body in (("Line", f' coordIndex="{index}"', coord), ("Bare", "", "")):
            parts.append(
                f'<ParticleSystem DEF="{name}_{part}" geometryType="POINT" maxParticles="120" '
                f'particleLifetime="{16 / self.clock.fps}" lifetimeVariation="0">'
                f'<PolylineEmitter DEF="{name}_{part}Emitter"{attrs} variation="0" '
                f'direction="{encode("SFVec3f", self.direction)}" speed="{self.speed}">{body}'
                '</PolylineEmitter></ParticleSystem>')
        return f'<Group DEF="{name}">' + "".join(parts) + "</Group>"

    def starts(self, item: dict) -> list[tuple]:
        """Where each live particle was born: its position less its travel."""
        info = particle_info(item)
        at = info.get("positions", ())
        return [xm.sub(tuple(at[3 * i:3 * i + 3]), xm.scale(self.velocity, age))
                for i, age in enumerate(info.get("ages", ()))]

    def on_line(self, item: dict) -> bool | None:
        starts = self.starts(item)
        return all(min(off_segment(q, a, b) for a, b in self.segments) < 1e-4
                   for q in starts) if starts else None

    def spread(self, item: dict) -> bool | None:
        starts = self.starts(item)
        if len(starts) < 20 * len(self.segments):
            return None
        return all(any(off_segment(q, a, b) < 1e-4 for q in starts) for a, b in self.segments)

    def leaves(self, item: dict) -> bool | None:
        v = particle_info(item).get("velocities", ())
        return all(near(v[i:i + 3], self.velocity) for i in range(0, len(v), 3)) if v else None

    def at_origin(self, item: dict) -> bool | None:
        starts = self.starts(item)
        return all(xm.norm(q) < 1e-4 for q in starts) if starts else None

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for tick in self.mesh_ticks:
            p.frames[tick] = [
                FrameCheck("Line", "set-index" if sends else "on-line", "births on the polylines", self.on_line, "mesh"),
                FrameCheck("Line", "spread", "births on every segment", self.spread, "mesh"),
                FrameCheck("Line", "velocity", "velocity is direction times speed", self.leaves,
                           "mesh"),
                FrameCheck("Bare", "no-coord", "births at the origin", self.at_origin, "mesh"),
            ]
        return p


class ParticleDrawing(Model):
    """What a particle is drawn with: texture coordinates by age, geometry, appearance and shadow."""

    node, root = "ParticleSystem", "Group"
    further = True
    parts = {"Card": "ParticleSystem", "Solid": "ParticleSystem", "Cell": "ParticleSystem",
             "CellEmitter": "VolumeEmitter"}
    outputs = {"Solid.castShadow": "SFBool"}
    stored = outputs
    covers = ("Card.geometryType", "Card.texCoord", "Card.texCoordKey", "Solid.geometry", "Solid.appearance",
              "Solid.castShadow", "CellEmitter.set_coordIndex")
    ticks = 18
    clocks = [(8, 0.0), (16, 0.0), (8, 3.0)]
    feed_ticks = (1, 4, 6, 9, 13)
    mesh_ticks = (1, 3, 4, 6, 8, 10, 13)
    LIFE = 16       # of a card, in frames
    PER_KEY = {"LINE": 2, "QUAD": 4, "TRIANGLE": 4}
    CELLS = {"near": (0, 1, 2, 3), "far": (4, 5, 6, 7)}
    rules = {
        "coordinates": Rule("40.4.5", "A particle that reaches a time in texCoordKey takes the next set of texture "
                            "coordinates and keeps it until the time after: two for a LINE and four for a QUAD or a "
                            "TRIANGLE."),
        "no-coordinates": Rule("40.4.5", "Texture coordinate ramps are ignored for POINT, SPRITE and GEOMETRY."),
        "geometry": Rule("40.4.5", "With geometryType GEOMETRY each particle is the node in geometry."),
        "appearance": Rule("40.4.5", "Particles are drawn with the appearance."),
        "shadow": Rule("12.3.5", "castShadow says whether the particles obstruct a light."),
        "events": Rule("4.4.8", "An event sets the field and is sent on."),
        "set-index": Rule("40.4.9", "The indices of a set_coordIndex event take the place of the authored ones: "
                          "particles start inside the volume they name."),
    }

    def configure(self, rng: random.Random) -> None:
        self.kind = rng.choice(("LINE", "QUAD", "TRIANGLE", "QUAD", "TRIANGLE", "POINT", "SPRITE", "GEOMETRY"))
        # Between two frames, so that no particle is on a key when it is looked at.
        self.keys = [0.0] + sorted(k + 0.5 for k in rng.sample(range(1, self.LIFE), rng.randint(1, 3)))
        corners = self.PER_KEY.get(self.kind, 4)
        self.coordinates = [[(rng.randint(0, 8) / 8, rng.randint(0, 8) / 8) for _ in range(corners)] for _ in self.keys]
        self.size = rng.choice((0.5, 1.0))
        self.color = tuple(rng.randint(0, 4) / 4 for _ in range(3))
        self.casts = rng.random() < 0.5
        self.cell = rng.choice(tuple(self.CELLS))
        self.told = rng.random() < 0.6
        if self.told:
            self.sends.append(Send(0, "CellEmitter.set_coordIndex", "MFInt32", self.tetrahedron(self.cell)))
        self.sends += [act(rng.randint(2, 12), "send {name}_Solid.geometry {name}_Spare"),
                       act(rng.randint(2, 12), "send {name}_Solid.appearance {name}_Green"),
                       Send(rng.randint(2, 12), "Solid.castShadow", "SFBool", rng.random() < 0.5)]

    @classmethod
    def tetrahedron(cls, cell: str) -> list[int]:
        a, b, c, d = cls.CELLS[cell]
        return [a, c, b, -1, a, b, d, -1, b, c, d, -1, c, a, d, -1]

    def xml(self, name: str) -> str:
        life = self.LIFE / self.clock.fps
        keys = " ".join(repr(k / self.clock.fps) for k in self.keys)
        points = encode("MFVec2f", [q for corners in self.coordinates for q in corners])
        corner = ((0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1))
        cells = encode("MFVec3f", [*corner, *((x + 5, y, z) for x, y, z in corner)])
        first = self.tetrahedron("far" if self.cell == "near" else "near") if self.told else self.tetrahedron(self.cell)
        common = f'particleLifetime="{life!r}" lifetimeVariation="0"'
        return (
            f'<Group DEF="{name}"><ParticleSystem DEF="{name}_Card" geometryType="{self.kind}" {common} '
            f'maxParticles="3" texCoordKey="{keys}"><ExplosionEmitter speed="1" variation="0"/>'
            f'<TextureCoordinate containerField="texCoord" point="{points}"/>'
            '<Box containerField="geometry"/></ParticleSystem>'
            f'<ParticleSystem DEF="{name}_Solid" geometryType="GEOMETRY" {common} maxParticles="3" '
            f'castShadow="{str(self.casts).lower()}"><ExplosionEmitter speed="0"/><Appearance>'
            f'<Material diffuseColor="{encode("SFColor", self.color)}"/></Appearance>'
            f'<Box containerField="geometry" size="{self.size} 1 1"/></ParticleSystem>'
            f'<ParticleSystem DEF="{name}_Cell" geometryType="POINT" {common} maxParticles="40">'
            f'<VolumeEmitter DEF="{name}_CellEmitter" speed="0" coordIndex="{encode("MFInt32", first)}">'
            f'<Coordinate point="{cells}"/></VolumeEmitter></ParticleSystem>'
            f'<Script><field name="spare" type="MFNode" accessType="initializeOnly">'
            f'<Box DEF="{name}_Spare" size="3 2 1"/><Appearance DEF="{name}_Green"><Material diffuseColor="0 1 0"/>'
            '</Appearance></field></Script></Group>')

    def sequenced(self, item: dict) -> bool | None:
        particles = particle_info(item)
        ages, got = particles.get("ages", ()), particles.get("texCoords", ())
        if not ages:
            return None
        def wanted(age):
            return self.coordinates[sum(key <= age * self.clock.fps for key in self.keys) - 1]
        return len(got) == len(ages) and all(
            near(uv[:2 * len(want)], [v for q in want for v in q]) for uv, want in zip(got, map(wanted, ages)))

    def inside(self, item: dict) -> bool | None:
        at = particle_info(item).get("positions", ())
        shift = 5.0 if self.cell == "far" else 0.0
        points = [(at[i] - shift, at[i + 1], at[i + 2]) for i in range(0, len(at), 3)]
        return all(min(q) >= -TOL and sum(q) <= 1 + TOL for q in points) if points else None

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        size, color, casts = (self.size, 1.0, 1.0), self.color, self.casts
        cell_told = any(s.field == "CellEmitter.set_coordIndex" for s in sends)
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick):
                if s.field == "Solid.castShadow":
                    casts = s.value
                    p.emit(tick, s.field, exact(casts), "events")
                elif s.value == "send {name}_Solid.geometry {name}_Spare":
                    size = (3.0, 2.0, 1.0)
                elif s.field == "send":
                    color = (0.0, 1.0, 0.0)
            p.store(tick, "Solid.castShadow", exact(casts), "events")
            checks = p.frames.setdefault(tick, [])
            if tick in self.feed_ticks:
                half = [v / 2 for v in size]
                checks += [
                    FrameCheck("Solid", "geometry", f"a box of {size}",
                               lambda item, half=half: near(item.get("boundsMax", ()), half)),
                    FrameCheck("Solid", "appearance", f"diffuse {color}",
                               lambda item, color=color: near(item["material"]["diffuse"], color)),
                    FrameCheck("Solid", "shadow", f"castShadow {casts}",
                               lambda item, casts=casts: item.get("castShadow") is casts)]
            if tick in self.mesh_ticks:
                if self.kind in self.PER_KEY:
                    checks.append(FrameCheck("Card", "coordinates", "the set of its age", self.sequenced, "mesh"))
                else:
                    checks.append(FrameCheck("Card", "no-coordinates", "no texture coordinates", lambda item:
                                             not any(particle_info(item).get("texCoords", ())), "mesh"))
                if cell_told or not self.told:
                    checks.append(FrameCheck("Cell", "set-index", "births inside the volume", self.inside, "mesh"))
        return p


MODELS = [Particles, PolylineParticles, ParticleDrawing]
