"""The samples a listener hears from a Sound or SpatialSound (clause 16).

One emitter plays constant channels from a known place in a rotated and moved
Transform. The listener is the viewer, or a ListenerPointSource. The models
compute the distance, cone, intensity and panning gains of 16.2.3, 16.4.17
and 16.4.18, and of the Web Audio equal-power panner, on each side.
"""

from __future__ import annotations

import math
import random
from typing import Any

from .framework import Rule, Send, encode
from .sound import sound_attenuation, spatial_attenuation
from .sound_signals import START, Block, SignalModel, mixed
from .x3dmath import quat, quat_conj, rotate

Vec = tuple[float, float, float]
Turn = tuple[float, float, float, float]    # an axis and an angle

# How a listener may face: turned, and also pitched, rolled or both.
FACINGS: tuple[Turn, ...] = (
    (0.0, 1.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.75), (0.0, 1.0, 0.0, 2.5), (1.0, 0.0, 0.0, -0.875),
    (0.0, 0.0, 1.0, 1.25), (0.48, 0.6, 0.64, 1.75), (-0.6, 0.8, 0.0, 2.75))
DIRECTIONS: tuple[Vec, ...] = ((0.0, 0.0, 1.0), (2.0, 0.0, -1.0), (0.5, -1.0, 2.0))


def dot(a: Vec, b: Vec) -> float:
    return sum(x * y for x, y in zip(a, b))


def minus(a: Vec, b: Vec) -> Vec:
    return a[0] - b[0], a[1] - b[1], a[2] - b[2]


def turned(v: Vec, angle: float) -> Vec:
    """`v` rotated about the y axis."""
    c, s = math.cos(angle), math.sin(angle)
    return c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]


def azimuth(to_source: Vec, facing: Turn) -> float:
    """Degrees to the right of straight ahead, folded so that behind is like ahead.

    `facing` turns a listener who looks along -z with +y up. The angle lies in the
    plane through the ears and the line of sight."""
    x, _, z = rotate(quat_conj(quat(facing)), to_source)
    angle = math.degrees(math.atan2(x, -z))
    if angle > 90:
        return 180 - angle
    return -180 - angle if angle < -90 else angle


def equal_power(channels: list[float], angle: float) -> tuple[float, float]:
    """Web Audio's equal-power pan of a mono or stereo frame."""
    if len(channels) == 1:
        x = math.radians((angle + 90) / 2)
        return channels[0] * math.cos(x), channels[0] * math.sin(x)
    left, right = channels
    if angle <= 0:
        x = math.radians(angle + 90)
        return left + right * math.cos(x), right * math.sin(x)
    x = math.radians(angle)
    return left * math.cos(x), left * math.sin(x) + right


def intensity_gain(intensity: float) -> float:
    """-20 dB just above zero, rising linearly in decibels to 0 dB at one."""
    return 10 ** (intensity - 1) if intensity > 0 else 0.0


def cone_gain(angle: float, inner: float, outer: float, outer_gain: float) -> float:
    """`angle` is off the axis; the two cone angles span the whole cone."""
    if angle <= inner / 2:
        return 1.0
    if angle >= outer / 2:
        return outer_gain
    return 1 + (outer_gain - 1) * (angle - inner / 2) / (outer / 2 - inner / 2)


class EmitterModel(SignalModel):
    """An emitter `N` in Transform `N_Place` that moves once and then turns during the run."""

    parts = {"Place": "Transform"}
    solo = True         # a scene has one listener
    ticks = 5
    atol = 2e-4

    def draw_places(self, rng: random.Random) -> None:
        self.channels = [rng.choice((0.25, 0.5))]
        if rng.random() < 0.6:
            self.channels = [self.channels[0], 0.125, 0.0625, 0.375, 0.3125, 0.1875][:rng.choice((2, 2, 4, 6))]
        # What reaches two speakers from a bus of one, two, four or six channels.
        self.stereo = mixed(self.channels, 2) if len(self.channels) > 2 else self.channels
        self.planes = [[c] * self.length for c in self.channels]
        self.shift = rng.choice(((0.0, 0.0, 0.0), (3.0, 1.0, -2.0)))
        self.turn = rng.choice((0.0, 0.5, -2.0))
        self.location = self.draw_location(rng)
        self.sends.append(Send(2, "location", "SFVec3f", self.draw_location(rng)))
        self.ear: Vec = rng.choice(((0.0, 0.0, 10.0), (1.0, 0.5, 2.0)))
        self.facing = rng.choice(FACINGS)
        self.gain = 1.0
        self.direction: Vec = rng.choice(DIRECTIONS)
        self.sends.append(Send(3, "direction", "SFVec3f", rng.choice(DIRECTIONS)))

    def draw_location(self, rng: random.Random) -> Vec:
        # Never straight above or below a listener, where a pan has no angle.
        return rng.choice((-7.5, -2.0, 4.25, 9.0)), rng.choice((0.0, 1.5)), rng.choice((-6.0, -1.25, 5.0))

    def placed(self, name: str, element: str) -> str:
        return (f'<Transform DEF="{name}_Place" translation="{" ".join(map(str, self.shift))}" '
                f'rotation="0 1 0 {self.turn}" scale="{" ".join(map(str, self.scale))}">{element}</Transform>')

    def heard_from(self, node: str) -> str:
        return (f'<{node} position="{" ".join(map(str, self.ear))}" '
                f'orientation="{encode("SFRotation", self.facing)}"/>')

    scale: Vec = (1.0, 1.0, 1.0)
    settings: dict[str, float] = {}      # further fields that may change

    def world(self, location: Vec) -> Vec:
        x, y, z = turned((location[0] * self.scale[0], location[1] * self.scale[1],
                          location[2] * self.scale[2]), self.turn)
        return x + self.shift[0], y + self.shift[1], z + self.shift[2]

    def frame(self, now: dict[str, Any]) -> tuple[float, float]:
        """The two output samples of the constant input, for the fields as they are `now`."""
        raise NotImplementedError

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        left: Block = []
        right: Block = []
        now: dict[str, Any] = {"location": self.location, "direction": self.direction, **self.settings}
        for tick in range(self.start, self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field in now:
                    now[s.field] = s.value
            a, b = self.frame(now)
            left += [a] * 64
            right += [b] * 64
        return left, right

    def rule_at(self, tick: int) -> str:
        return self.rule


class SpatialSoundSignal(EmitterModel):
    """SpatialSound's distance models, cone and equal-power panning."""

    node = root = "SpatialSound"
    covers = ("location", "direction", "distanceModel", "referenceDistance", "maxDistance",
              "rolloffFactor", "coneInnerAngle", "coneOuterAngle", "coneOuterGain", "intensity", "gain",
              "spatialize", "enabled")
    rules = {
        "source-start": START,
        "linear": Rule("16.4.18", "LINEAR falls linearly from referenceDistance to maxDistance."),
        "inverse": Rule("16.4.18", "INVERSE falls as referenceDistance over the scaled distance."),
        "exponential": Rule("16.4.18", "EXPONENTIAL is the distance ratio to the power -rolloffFactor."),
        "cone": Rule("16.4.18", "The gain is full within coneInnerAngle, coneOuterGain outside "
                                "coneOuterAngle, and linear in the angle between them."),
        "pan": Rule("16.4.18", "The equal-power pan follows the azimuth from the listener's line of sight."),
        "centred": Rule("16.4.18", "With spatialize FALSE the direction to the source has no effect."),
        "level": Rule("16.4.18", "intensity from 0 to 1 spans -20 dB to 0 dB, and gain is a linear factor."),
        "off": Rule("16.3.3", "A disabled SpatialSound is silent."),
    }

    def configure(self, rng: random.Random) -> None:
        self.draw_places(rng)
        self.rule = rng.choice([r for r in self.rules if r != "source-start"])
        self.model = {"linear": "LINEAR", "inverse": "INVERSE", "exponential": "EXPONENTIAL"}.get(
            self.rule, "LINEAR")
        self.rolloff = rng.choice((0.5, 1.0)) if len(self.rule) > 5 and self.rule != "centred" else 0.0
        self.reference, self.maximum = rng.choice(((1.0, 40.0), (4.0, 12.0)))
        self.inner, self.outer, self.outer_gain = 6.283185, 6.283185, 0.0
        if self.rule == "cone":
            self.inner, self.outer = rng.choice(((1.0, 2.0), (1.0, 5.0), (2.0, 6.0)))
            self.outer_gain = rng.choice((0.0, 0.25))
        self.intensity = 1.0
        if self.rule == "level":
            self.intensity, self.gain = rng.choice((0.0, 0.25, 0.5)), rng.choice((1.0, -2.0))
        self.listener = rng.random() < 0.7

    def xml(self, name: str) -> str:
        return self.heard_from("ListenerPointSource" if self.listener else "Viewpoint") + self.placed(name, (
            f'<SpatialSound DEF="{name}" location="{" ".join(map(str, self.location))}" '
            f'direction="{" ".join(map(str, self.direction))}" distanceModel="{self.model}" '
            f'referenceDistance="{self.reference}" maxDistance="{self.maximum}" rolloffFactor="{self.rolloff}" '
            f'coneInnerAngle="{self.inner}" coneOuterAngle="{self.outer}" coneOuterGain="{self.outer_gain}" '
            f'intensity="{self.intensity}" gain="{self.gain}" enabled="{str(self.rule != "off").lower()}" '
            f'spatialize="{str(self.rule != "centred").lower()}">{self.pcm(self.planes)}</SpatialSound>'))

    def frame(self, now: dict[str, Any]) -> tuple[float, float]:
        if self.rule == "off":
            return 0.0, 0.0
        to_source = minus(self.world(now["location"]), self.ear)
        distance = math.sqrt(dot(to_source, to_source))
        level = self.gain * intensity_gain(self.intensity)
        level *= spatial_attenuation(self.model, distance, self.reference, self.maximum, self.rolloff)
        axis = turned(now["direction"], self.turn)
        off_axis = math.acos(-dot(axis, to_source) / distance / math.sqrt(dot(axis, axis)))
        level *= cone_gain(off_axis, self.inner, self.outer, self.outer_gain)
        angle = 0.0 if self.rule == "centred" else azimuth(to_source, self.facing)
        left, right = equal_power(self.stereo, angle)
        return level * left, level * right


class SoundSignal(EmitterModel):
    """Sound's two ellipsoids and squared pan factors, heard from the view."""

    node = root = "Sound"
    covers = ("location", "direction", "minFront", "minBack", "maxFront", "maxBack", "intensity",
              "spatialize", "enabled")
    rules = {
        "source-start": START,
        "ellipsoids": Rule("16.4.17", "The level falls linearly in decibels from the inner ellipsoid to "
                                      "-20 dB at the outer one, in the Sound's own coordinates."),
        "pan": Rule("16.2.3", "The sides are scaled by 1 - pan^2 and 1 - (1 - pan)^2, where pan runs "
                              "linearly with azimuth from left to right (finding SOUND-CLASSIC-PAN).", "reading"),
        "intensity": Rule("16.4.17", "intensity from 0 to 1 spans -20 dB to 0 dB, and 0 is silent."),
        "unpanned": Rule("16.4.17", "With spatialize FALSE the direction to the source has no effect; "
                                    "a mono source is centred with equal power.", "reading"),
        "off": Rule("16.3.3", "A disabled Sound is silent."),
    }

    def configure(self, rng: random.Random) -> None:
        self.draw_places(rng)
        self.rule = rng.choice([r for r in self.rules if r != "source-start"])
        self.inner, self.outer = (100.0, 100.0), (200.0, 200.0)
        if self.rule == "ellipsoids":
            self.inner = rng.choice(((3.0, 1.0), (1.0, 4.0)))
            self.outer = rng.choice(((20.0, 15.0), (30.0, 10.0)))
            self.scale = rng.choice(((1.0, 1.0, 1.0), (2.0, 1.0, 0.5)))
            for tick, field, value in ((2, "minFront", 2.0), (3, "minBack", 0.5), (3, "maxFront", 25.0), (4, "maxBack", 12.0)):
                self.sends.append(Send(tick, field, "SFFloat", value))
        self.settings = dict(zip(("minFront", "minBack", "maxFront", "maxBack"), (*self.inner, *self.outer)))
        self.intensity = rng.choice((0.0, 0.25, 0.5)) if self.rule == "intensity" else 1.0

    def xml(self, name: str) -> str:
        return self.heard_from("Viewpoint") + self.placed(name, (
            f'<Sound DEF="{name}" location="{" ".join(map(str, self.location))}" '
            f'direction="{" ".join(map(str, self.direction))}" minFront="{self.inner[0]}" '
            f'minBack="{self.inner[1]}" maxFront="{self.outer[0]}" maxBack="{self.outer[1]}" '
            f'intensity="{self.intensity}" enabled="{str(self.rule != "off").lower()}" '
            f'spatialize="{str(self.rule in ("pan", "off")).lower()}">'
            f'{self.pcm(self.planes)}</Sound>'))

    def frame(self, now: dict[str, Any]) -> tuple[float, float]:
        if self.rule == "off":
            return 0.0, 0.0
        x, y, z = turned(minus(self.ear, self.shift), -self.turn)
        ear = minus((x / self.scale[0], y / self.scale[1], z / self.scale[2]), now["location"])
        distance = math.sqrt(dot(ear, ear))
        alignment = dot(ear, now["direction"]) / distance / math.sqrt(dot(now["direction"], now["direction"]))
        level = intensity_gain(self.intensity) * sound_attenuation(
            distance, alignment, (now["minFront"], now["minBack"]), (now["maxFront"], now["maxBack"]))
        # The clause gives no split of a mono source between two speakers.
        left = right = math.sqrt(0.5) if len(self.stereo) == 1 else 1.0
        if self.rule == "pan":
            pan = (azimuth(minus(self.world(now["location"]), self.ear), self.facing) + 90) / 180
            left, right = 1 - pan ** 2, 1 - (1 - pan) ** 2
        return level * left * self.stereo[0], level * right * self.stereo[-1]


MODELS = [SpatialSoundSignal, SoundSignal]
