"""Doppler shifts and binaural rendering of a SpatialSound (clause 16).

16.4.13 and 16.4.18 ask for a frequency shift caused by velocity and for a head
related transfer function, and give no formula for either. DopplerSignal uses the
classical shift for a source and a listener moving in still air. HrtfSignal
checks what holds for any head that is symmetric and nearly spherical: which ear
hears first and by how much, that low frequencies pass round the head, and
that the level follows the distance model.
"""

from __future__ import annotations

import math
import random

from .framework import FrameCheck, Prediction, Rule, Send, encode
from .sound import spatial_attenuation
from .sound_signals import FRAMES, RATE, START, Block, SignalModel, samples_match
from .sound_spatial import FACINGS, Vec, dot, minus, turned
from .x3dmath import quat, rotate

SPEED_OF_SOUND = 343.0      # m/s in dry air at 20 degrees Celsius


def doppler_ratio(towards: Vec, source: Vec, listener: Vec) -> float:
    """Heard over sent frequency; `towards` points from the listener to the source."""
    distance = math.sqrt(dot(towards, towards))
    return ((SPEED_OF_SOUND + dot(listener, towards) / distance)
            / (SPEED_OF_SOUND + dot(source, towards) / distance))


def scaled(v: Vec, k: float) -> Vec:
    return v[0] * k, v[1] * k, v[2] * k


def plus(a: Vec, b: Vec) -> Vec:
    return a[0] + b[0], a[1] + b[1], a[2] + b[2]


def same_at_both(item: dict, atol: float = 0.0) -> bool:
    left, right = item.get("left"), item.get("right")
    return bool(left) and bool(right) and all(abs(a - b) <= atol for a, b in zip(left, right))


class DopplerSignal(SignalModel):
    """A tone or a ramp from a SpatialSound while it or its listener moves."""

    node = root = "SpatialSound"
    parts = {"Place": "Transform", "Ear": "ListenerPointSource"}
    solo = True         # a scene has one listener
    clocks = [(125, 0.0)]
    ticks = 7
    covers = ("dopplerEnabled", "location", "Place.translation", "Ear.dopplerEnabled", "Ear.position")
    rules = {
        "source": Rule("16.4.18", "A source that moves in the hierarchy at v towards the listener is "
                                  "heard at c / (c - v) of its frequency, with c = 343 m/s.", "reading"),
        "listener": Rule("16.4.13", "A listener that moves at v towards the source hears (c + v) / c "
                                    "of its frequency.", "reading"),
        "both": Rule("16.4.13", "Velocities of source and listener along the line between them "
                                "combine as (c + listener) / (c - source).", "reading"),
        "across": Rule("16.4.18", "Motion across the line between them shifts nothing.", "reading"),
        "together": Rule("16.4.13", "Without relative motion the frequency stays as it was sent."),
        "still": Rule("16.4.18", "A source at rest is heard at the frequency it sends."),
        "off": Rule("16.4.18", "Without either dopplerEnabled field TRUE, motion shifts nothing."),
    }

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice(list(self.rules))
        self.kind = rng.choice(("tone", "ramp"))
        self.frequency = rng.choice((250.0, 440.0, 1000.0))
        self.enabled = (False, False) if self.rule == "off" else rng.choice(
            ((True, False), (False, True), (True, True)))
        # A long way off, so that a tick's motion hardly turns the line between them.
        heading = rng.choice((0.0, 0.7, 2.0, -1.2))
        rise = rng.choice((0.0, 0.0, 0.5, -1.25))
        away = turned((0.0, math.sin(rise), -math.cos(rise)), heading)
        side = turned((1.0, 0.0, 0.0), heading)
        self.at = scaled(away, 400.0)
        speeds = (-90.0, -30.0, 20.0, 60.0, 120.0)
        still: Vec = (0.0, 0.0, 0.0)
        self.velocity, self.ear_velocity = still, still
        if self.rule in ("source", "both", "off"):
            self.velocity = plus(scaled(away, rng.choice(speeds)), scaled(side, rng.choice((0.0, 40.0))))
        if self.rule in ("listener", "both"):
            self.ear_velocity = plus(scaled(away, rng.choice(speeds)), scaled(side, rng.choice((0.0, 40.0))))
        if self.rule == "across":
            self.velocity = scaled(side, rng.choice((-60.0, 60.0)))
        if self.rule == "together":
            self.velocity = self.ear_velocity = plus(scaled(away, 60.0), scaled(side, 40.0))
        # The clause names the hierarchy: move the node itself, or its Transform.
        self.by_transform = rng.random() < 0.6
        for tick in range(self.clock.ticks):
            seconds = tick / self.clock.fps
            if self.velocity != still:
                moved = scaled(self.velocity, seconds)
                self.sends.append(Send(tick, "Place.translation", "SFVec3f", moved) if self.by_transform
                                  else Send(tick, "location", "SFVec3f", plus(self.at, moved)))
            if self.ear_velocity != still:
                self.sends.append(Send(tick, "Ear.position", "SFVec3f", scaled(self.ear_velocity, seconds)))

    def xml(self, name: str) -> str:
        flag = [str(e).lower() for e in self.enabled]
        if self.kind == "tone":
            source = f'<OscillatorSource frequency="{self.frequency}"/>'
        else:
            # Interpolation between the samples of a ramp is exact.
            ramp = [i / 1024 for i in range(1024)]
            text = " ".join(f"{x!r}" for x in ramp)
            source = f'<BufferAudioSource sampleRate="{RATE}" numberOfChannels="1" buffer="{text}"/>'
        return (f'<ListenerPointSource DEF="{name}_Ear" dopplerEnabled="{flag[1]}"/>'
                f'<Transform DEF="{name}_Place"><SpatialSound DEF="{name}" rolloffFactor="0" '
                f'location="{" ".join(map(repr, self.at))}" spatialize="false" '
                f'dopplerEnabled="{flag[0]}">{source}</SpatialSound></Transform>')

    def ratio(self, sends: list[Send], tick: int) -> float:
        """The shift at a tick after the motion has settled, from the inputs sent."""
        def motion(*fields: str) -> tuple[Vec, Vec]:
            """How far a node has gone by the tick, and its velocity."""
            path = [s for s in sends if s.field in fields]
            if not path:
                return (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
            gone = minus(path[tick].value, path[0].value)
            return gone, scaled(gone, self.clock.fps / tick)
        if self.rule == "off":
            return 1.0
        moved, velocity = motion("location", "Place.translation")
        ear, ear_velocity = motion("Ear.position")
        return doppler_ratio(minus(plus(self.at, moved), ear), velocity, ear_velocity)

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        moves = [s for s in sends if s.field != "samples"]
        whole = {f: [s.tick for s in moves if s.field == f] for f in {s.field for s in moves}}
        if any(ticks != list(range(self.clock.ticks)) for ticks in whole.values()):
            return p        # shrinking took a step out of the motion
        for tick in sorted({s.tick for s in sends if s.field == "samples"}):
            if tick >= 2:
                p.frames[tick] = [self.check(self.ratio(moves, tick))]
        return p

    def check(self, ratio: float) -> FrameCheck:
        """The pitch within a block. The clause leaves open where a new velocity
        takes effect, and so the phase."""
        half = math.sqrt(0.5)       # one channel centred between two speakers
        slope = half * ratio / 1024
        turn = 2 * math.cos(2 * math.pi * self.frequency * ratio / RATE)

        def check(item: dict) -> bool:
            if not same_at_both(item):
                return False
            x = item["left"]
            if self.kind == "ramp":
                return abs((x[-1] - x[0]) / (len(x) - 1) - slope) <= 2e-4 * slope
            # Samples of a sine satisfy x[n - 1] + x[n + 1] = 2 cos(w) x[n].
            power = sum(b * b for b in x[1:-1])
            fit = sum((a + c) * b for a, b, c in zip(x, x[1:], x[2:])) / power if power else math.inf
            return (abs(fit - turn) <= 2e-4 * (2 - turn) + 1e-6
                    and max(abs(a + c - fit * b) for a, b, c in zip(x, x[1:], x[2:])) <= 1e-4)
        return FrameCheck("", self.rule, f"{self.kind} at {ratio:.6f} of its rate", check)


def ear_delay(sine: float, radius: float) -> float:
    """Seconds by which the far ear hears a distant source later (Woodworth and
    Schlosberg, 1954). `sine` is that of the angle from the median plane."""
    return radius / SPEED_OF_SOUND * (math.asin(sine) + sine)


class HrtfSignal(SignalModel):
    """A step in level from a SpatialSound with enableHRTF, heard by two ears."""

    node = root = "SpatialSound"
    parts = {"Ear": "ListenerPointSource"}
    solo = True
    clocks = [(125, 0.0)]
    ticks = 6
    atol = 2e-4
    covers = ("enableHRTF", "spatialize", "Ear.interauralDistance", "Ear.orientation",
              "location")
    rules = {
        "source-start": START,
        "median": Rule("16.4.18", "A source in the plane midway between the ears sounds the same at "
                                  "both.", "reading"),
        "first": Rule("16.4.18", "The nearer ear hears a source first, by the time sound takes round a "
                                 "sphere as wide as interauralDistance.", "reading"),
        "shadow": Rule("16.4.18", "The nearer ear gets the greater part of a sudden change, and "
                                  "the far ear lies in the head's shadow.", "reading"),
        "settled": Rule("16.4.18", "The lowest frequencies pass round the head: both ears settle on "
                                   "the level that distance, gain and intensity give.", "reading"),
        "centred": Rule("16.4.18", "With spatialize FALSE the direction to the source has no effect."),
    }
    SIDES = ((90, 0), (50, 0), (30, 0), (130, 0), (60, 30), (90, -45))
    MEDIAN = ((0, 0), (180, 0), (0, 40), (0, -60), (180, 40))

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice([r for r in self.rules if r != "source-start"])
        across, up = map(math.radians, rng.choice(self.MEDIAN if self.rule == "median" else self.SIDES))
        self.mirrored = self.rule != "median" and rng.random() < 0.5
        self.sine = math.sin(across) * math.cos(up)
        distance = rng.choice((2.0, 8.0))
        self.facing = rng.choice(FACINGS)
        self.ear: Vec = rng.choice(((0.0, 0.0, 0.0), (1.0, 0.5, 2.0)))
        side = -1 if self.mirrored else 1
        self.location = plus(self.ear, rotate(quat(self.facing), (
            side * distance * self.sine, distance * math.sin(up), -distance * math.cos(across) * math.cos(up))))
        self.rolloff, self.gain, self.input = rng.choice((0.0, 1.0)), rng.choice((1.0, -0.5)), rng.choice((0.25, 0.5))
        self.level = self.gain * self.input * spatial_attenuation("INVERSE", distance, 1.0, 10000.0, self.rolloff)
        self.width = rng.choice((0.175, 0.175, 0.3, 0.6))     # metres between the ears

    def xml(self, name: str) -> str:
        return (f'<ListenerPointSource DEF="{name}_Ear" position="{" ".join(map(repr, self.ear))}" '
                f'orientation="{encode("SFRotation", self.facing)}" interauralDistance="{self.width}"/>'
                f'<SpatialSound DEF="{name}" location="{" ".join(map(repr, self.location))}" '
                f'enableHRTF="true" rolloffFactor="{self.rolloff}" gain="{self.gain}" '
                f'spatialize="{str(self.rule != "centred").lower()}">'
                f'{self.pcm([[self.input] * self.length])}</SpatialSound>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        level = self.level
        settled: Block = [level] * FRAMES
        centred: Block = [level * math.sqrt(0.5)] * FRAMES
        for tick in sorted({s.tick for s in sends if s.field == "samples"}):
            if tick < self.start:
                p.frames[tick] = [samples_match("", "source-start", [0.0] * FRAMES, [0.0] * FRAMES, 1e-6)]
            elif self.rule == "centred":
                p.frames[tick] = [samples_match("", "centred", centred, centred, self.atol)]
            elif self.rule == "median":
                p.frames[tick] = [FrameCheck("", "median", "the same samples at both ears", self.both_ears)]
            elif self.rule == "settled" and tick >= self.start + 2:
                p.frames[tick] = [samples_match("", "settled", settled, settled, self.atol)]
            elif tick == self.start and self.rule in ("first", "shadow"):
                p.frames[tick] = [self.arrival() if self.rule == "first" else self.shadow()]
        return p

    @staticmethod
    def both_ears(item: dict) -> bool:
        return same_at_both(item, 1e-5) and any(item["left"])

    def ears(self, item: dict) -> tuple[list[float], list[float]] | None:
        """The nearer ear's samples and the far ear's."""
        left, right = item.get("left"), item.get("right")
        if not left or not right or not any(left) or not any(right):
            return None
        return (left, right) if self.mirrored else (right, left)

    def arrival(self) -> FrameCheck:
        delay = ear_delay(self.sine, self.width / 2) * RATE

        def check(item: dict) -> bool:
            ears = self.ears(item)
            if ears is None:
                return False
            near, far = (next(i for i, x in enumerate(e) if x) for e in ears)
            # A delay between samples starts in the sample before it.
            return abs(far - near - delay) <= 1.0
        return FrameCheck("", "first", f"the far ear {delay:.2f} samples later", check)

    def shadow(self) -> FrameCheck:
        def check(item: dict) -> bool:
            ears = self.ears(item)
            if ears is None:
                return False
            near, far = (max(abs(b - a) for a, b in zip([0.0, *e], e)) for e in ears)
            return near > 1.25 * far
        return FrameCheck("", "shadow", "a sharper onset at the nearer ear", check)


MODELS = [DopplerSignal, HrtfSignal]
