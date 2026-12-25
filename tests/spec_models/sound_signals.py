"""The samples that audio sources and processing nodes render (clause 16).

Each case is one AudioDestination over a short audio graph. Its input is a
BufferAudioSource with authored PCM at the render rate, so every input sample
is known. The runner renders 64 frames at 8 kHz per tick, which is one tick of
the 125 Hz clock, and returns the samples of each destination. The models
compute the same samples from the formulas of the Web Audio API, to which
16.2.5 maps the X3D audio nodes. Where 16.4 states its own rule, as for
DynamicsCompressor attack and release, the model follows 16.4.
"""

from __future__ import annotations

import math
import random
from collections.abc import Sequence

from .framework import ACT, FrameCheck, Model, Prediction, Rule, Send, act, exact

RATE = 8000
FRAMES = 64

Block = list[float | None]


def samples_match(name: str, rule: str, left: Block, right: Block, atol: float) -> FrameCheck:
    """A block of stereo samples. A None sample is one the clause leaves open."""
    def check(item: dict) -> bool | None:
        got = item.get("left"), item.get("right")
        if None in got or any(len(side) != FRAMES for side in got):
            return False
        pairs = [(a, e) for side, want in zip(got, (left, right))
                 for a, e in zip(side, want) if e is not None]
        if not pairs:
            return None
        return all(a is not None and abs(a - e) <= atol for a, e in pairs)

    peak = max((abs(e) for e in left + right if e is not None), default=0.0)
    head = [None if e is None else round(e, 5) for e in left[:4]]
    return FrameCheck(name, rule, f"samples {head}... with peak {peak:.5f}", check)


def with_unused_parts(parts: dict[str, str], name: str, xml: str) -> str:
    """Add the parts a case does not use, unconnected, so that each case has all of them."""
    return xml + "".join(f'<{tag} DEF="{name}_{sub}"/>' for sub, tag in parts.items()
                         if f'DEF="{name}_{sub}"' not in xml)


class SignalModel(Model):
    """A model of rendered samples. `signal` gives them for the whole run."""

    node = "AudioDestination"
    root = "AudioDestination"
    clocks = [(125, 0.0), (125, 8.0)]
    ticks = 6
    audio = True
    atol = 5e-5
    start = 1       # the tick at which the source of a case starts

    def __init__(self, rng: random.Random, clock):
        super().__init__(rng, clock)
        self.sends += [act(k, "samples") for k in range(clock.ticks)]
        self.sends.sort(key=lambda s: s.tick)

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        """Left and right samples from the frame at which the source starts."""
        raise NotImplementedError

    def rule_at(self, tick: int) -> str:
        raise NotImplementedError

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        left, right = self.signal([s for s in sends if s.type != ACT])
        silent: Block = [0.0] * (self.start * FRAMES)
        left, right = silent + left, silent + right
        for tick in sorted({s.tick for s in sends if s.field == "samples"}):
            at = slice(tick * FRAMES, (tick + 1) * FRAMES)
            rule = "source-start" if tick < self.start else self.rule_at(tick)
            p.frames.setdefault(tick, []).append(
                samples_match("", rule, left[at], right[at], self.atol))
        return p

    # ---------------------------------------------------------- the input

    @property
    def length(self) -> int:
        """Frames from the source's start to the end of the run."""
        return (self.clock.ticks - self.start) * FRAMES

    def draw_input(self, rng: random.Random, channels: int, peak: float = 1.0) -> None:
        """Noise, exactly representable, that lasts to the end of the run."""
        self.planes = [[peak * rng.randint(-64, 64) / 64 for _ in range(self.length)]
                       for _ in range(channels)]

    def pcm(self, planes: Sequence[Sequence[float]], more: str = "") -> str:
        text = " ".join(f"{x:g}" for plane in planes for x in plane)
        return (f'<BufferAudioSource startTime="{self.clock.time(self.start)}" '
                f'sampleRate="{RATE}" numberOfChannels="{len(planes)}" buffer="{text}" {more}/>')


START = Rule("8.2.4.3", "A source renders nothing before its startTime.")


# ------------------------------------------------------------ BiquadFilter

def biquad_coefficients(kind: str, frequency: float, q: float, gain: float, rate: float = RATE
                        ) -> tuple[float, float, float, float, float]:
    """b0 b1 b2 a1 a2, normalized by a0. `q` is linear and `gain` is in dB."""
    w = 2 * math.pi * frequency / rate
    c, s = math.cos(w), math.sin(w)
    a = 10 ** (gain / 40)
    alpha = s / (2 * q)
    shelf = 2 * math.sqrt(a) * (s / 2 * math.sqrt(2))      # a shelf slope of 1
    b, d = {
        "LOWPASS": (((1 - c) / 2, 1 - c, (1 - c) / 2), (1 + alpha, -2 * c, 1 - alpha)),
        "HIGHPASS": (((1 + c) / 2, -(1 + c), (1 + c) / 2), (1 + alpha, -2 * c, 1 - alpha)),
        "BANDPASS": ((alpha, 0.0, -alpha), (1 + alpha, -2 * c, 1 - alpha)),
        "NOTCH": ((1.0, -2 * c, 1.0), (1 + alpha, -2 * c, 1 - alpha)),
        "ALLPASS": ((1 - alpha, -2 * c, 1 + alpha), (1 + alpha, -2 * c, 1 - alpha)),
        "PEAKING": ((1 + alpha * a, -2 * c, 1 - alpha * a),
                    (1 + alpha / a, -2 * c, 1 - alpha / a)),
        "LOWSHELF": ((a * ((a + 1) - (a - 1) * c + shelf), 2 * a * ((a - 1) - (a + 1) * c),
                      a * ((a + 1) - (a - 1) * c - shelf)),
                     ((a + 1) + (a - 1) * c + shelf, -2 * ((a - 1) + (a + 1) * c),
                      (a + 1) + (a - 1) * c - shelf)),
        "HIGHSHELF": ((a * ((a + 1) + (a - 1) * c + shelf), -2 * a * ((a - 1) + (a + 1) * c),
                       a * ((a + 1) + (a - 1) * c - shelf)),
                      ((a + 1) - (a - 1) * c + shelf, 2 * ((a - 1) - (a + 1) * c),
                       (a + 1) - (a - 1) * c - shelf)),
    }[kind]
    return b[0] / d[0], b[1] / d[0], b[2] / d[0], d[1] / d[0], d[2] / d[0]


def biquad(x: Sequence[float], coefficients: tuple[float, float, float, float, float]) -> Block:
    b0, b1, b2, a1, a2 = coefficients
    out: Block = []
    x1 = x2 = y1 = y2 = 0.0
    for sample in x:
        y = b0 * sample + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x1, x2, y1, y2 = sample, x1, y, y1
        out.append(y)
    return out


def detuned(frequency: float, cents: float) -> float:
    return frequency * 2 ** (cents / 1200)


class BiquadFilterSignal(SignalModel):
    """Noise through one filter, in one or two channels."""

    node = "BiquadFilter"
    parts = {"Filter": "BiquadFilter"}
    start = 2
    covers = ("Filter.type", "Filter.frequency", "Filter.detune", "Filter.qualityFactor",
              "Filter.gain", "Filter.enabled")
    KINDS = ("LOWPASS", "HIGHPASS", "BANDPASS", "LOWSHELF", "HIGHSHELF", "PEAKING", "NOTCH", "ALLPASS")
    rules = {
        "source-start": START,
        **{kind.lower(): Rule("16.4.4", f"{kind} has the {kind.lower()} response of Table 16.2 "
                                        "at the detuned frequency.") for kind in KINDS},
        "disabled": Rule("16.3.4", "A disabled filter passes its input through."),
    }

    def configure(self, rng: random.Random) -> None:
        self.draw_input(rng, rng.choice((1, 2)), 0.25)
        self.kind = rng.choice(self.KINDS)
        self.frequency = rng.choice((200.0, 440.0, 1000.0, 1700.0))
        self.detune = rng.choice((0.0, 0.0, 700.0, 1200.0))
        self.q = rng.choice((0.5, 1.0, 1.0, 4.0))
        self.gain = rng.choice((-12.0, -3.0, 1.0, 6.0))
        self.enabled = rng.random() < 0.9
        # A change before any input arrives leaves no filter history to define.
        if rng.random() < 0.5:
            field, value = rng.choice((("frequency", 640.0), ("detune", 300.0),
                                       ("qualityFactor", 2.0), ("gain", 9.0)))
            self.sends.append(Send(1, f"Filter.{field}", "SFFloat", value))
        self.first_kind = self.kind
        if rng.random() < 0.3:
            self.first_kind = rng.choice(self.KINDS)
            self.sends.append(Send(1, "Filter.type", "SFString", self.kind))

    def xml(self, name: str) -> str:
        return (f'<AudioDestination DEF="{name}"><BiquadFilter DEF="{name}_Filter" type="{self.first_kind}" '
                f'frequency="{self.frequency}" detune="{self.detune}" qualityFactor="{self.q}" '
                f'gain="{self.gain}" enabled="{str(self.enabled).lower()}">'
                f'{self.pcm(self.planes)}</BiquadFilter></AudioDestination>')

    def rule_at(self, tick: int) -> str:
        return self.kind.lower() if self.enabled else "disabled"

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        now = {"frequency": self.frequency, "detune": self.detune, "qualityFactor": self.q,
               "gain": self.gain, "type": self.first_kind}
        now.update({s.field.removeprefix("Filter."): s.value for s in sends})
        out = [list(plane) for plane in self.planes]
        if self.enabled:
            coefficients = biquad_coefficients(
                now["type"], detuned(now["frequency"], now["detune"]), now["qualityFactor"], now["gain"])
            out = [biquad(plane, coefficients) for plane in self.planes]
        return out[0], out[-1]


# ------------------------------------------------- Delay, WaveShaper, Convolver

def shape(x: float, curve: Sequence[float]) -> float:
    """WaveShaper's curve lookup: -1 to 1 spans the curve, linearly interpolated."""
    v = (len(curve) - 1) / 2 * (x + 1)
    if v <= 0:
        return curve[0]
    if v >= len(curve) - 1:
        return curve[-1]
    k = math.floor(v)
    return (1 - (v - k)) * curve[k] + (v - k) * curve[k + 1]


def delayed(x: Sequence[float], frames: float) -> Block:
    """The input `frames` earlier, linearly interpolated between samples."""
    whole = math.floor(frames)
    part = frames - whole

    def at(i: int) -> float:
        return x[i] if i >= 0 else 0.0
    return [(1 - part) * at(n - whole) + (part * at(n - whole - 1) if part else 0.0)
            for n in range(len(x))]


def response_scale(response: Sequence[float], rate: float) -> float:
    """The equal-power scale of a normalized one-channel impulse response."""
    power = math.sqrt(sum(h * h for h in response) / len(response))
    return 0.00125 / max(power, 0.000125) * 44100 / rate


def convolved(x: Sequence[float], response: Sequence[float]) -> Block:
    taps = [(i, h) for i, h in enumerate(response) if h]
    return [sum(h * x[n - i] for i, h in taps if i <= n) for n in range(len(x))]


class ProcessorSignal(SignalModel):
    """Noise through a Delay, WaveShaper, Convolver or Gain."""

    node = "Delay"
    parts = {"Delay": "Delay", "WaveShaper": "WaveShaper", "Convolver": "Convolver", "Gain": "Gain"}
    ticks = 7
    rules = {
        "source-start": START,
        "gain": Rule("16.3.4", "gain is a linear factor on the output, and a negative one inverts it."),
        "delay": Rule("16.4.10", "The output is the input delayTime seconds earlier."),
        "delay-change": Rule("16.4.10", "A new delayTime reads the input received before the change."),
        "tail": Rule("16.3.4", "After its input ends, a delay goes on for tailTime seconds "
                               "(finding SND-8).", "reading"),
        "delay-max": Rule("16.4.10", "delayTime is limited to maxDelayTime."),
        "shape": Rule("16.4.21", "Each sample is looked up in curve, which spans -1 to 1 with "
                                 "linear interpolation and holds its end values."),
        "oversample": Rule("16.4.21", "Oversampling leaves a constant input at its curve value.", "reading"),
        "convolve": Rule("16.4.9", "The output is the linear convolution of the input and buffer."),
        "normalize": Rule("16.4.9", "normalize scales the response by its equal-power factor."),
        "disabled": Rule("16.3.4", "A disabled processor passes its input through."),
    }
    DELAYS = ("delay", "delay-change", "tail", "delay-max")
    covers = ("Delay.delayTime", "Delay.maxDelayTime", "Delay.tailTime", "Delay.enabled", "WaveShaper.curve",
              "WaveShaper.oversample", "Convolver.buffer", "Convolver.normalize", "Gain.gain")

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice([r for r in self.rules if r != "source-start"])
        self.gain = rng.choice((1.0, -1.0, 0.5, 2.0))
        self.draw_input(rng, rng.choice((1, 2)), 1.25 if self.rule == "shape" else 0.5)
        self.body = self.rule if self.rule != "disabled" else rng.choice(("gain", "delay", "shape", "convolve"))
        self.curve = [rng.randint(-8, 8) / 8 for _ in range(rng.choice((2, 3, 5, 8)))]
        self.oversample = "NONE"
        if self.rule == "oversample":
            self.oversample = rng.choice(("2X", "4X"))
            self.planes = [[rng.randint(-8, 8) / 8] * self.length for _ in self.planes]
        self.max_delay = 1.0
        # Delays reach from part of a sample to several blocks.
        self.delay = rng.choice((0.0, 1.0, 2.5, 37.0, 64.0, 65.0, 150.25)) / RATE
        if self.rule == "delay-max":
            self.max_delay = rng.choice((16.0, 96.0)) / RATE
            self.delay = 2 * self.max_delay
        self.tail = 0
        self.stop = self.clock.ticks
        if self.rule == "tail":
            self.delay, self.stop, self.tail = 150 / RATE, 3, rng.choice((0, 64, 125, 250))
        if self.rule == "delay-change":
            self.sends.append(Send(4, "Delay.delayTime", "SFTime", rng.choice((0.0, 5.0, 90.0)) / RATE))
        self.response = [rng.randint(-8, 8) / 16 for _ in range(rng.choice((1, 3, 63, 64, 65, 200)))]
        self.response[-1] = 0.5
        if self.rule == "gain" and rng.random() < 0.5:
            self.sends.append(Send(3, "Gain.gain", "SFFloat", rng.choice((-0.5, 0.25))))

    def element(self) -> tuple[str, str]:
        if self.body in ("shape", "oversample"):
            curve = " ".join(f"{c:g}" for c in self.curve)
            return "WaveShaper", f'curve="{curve}" oversample="{self.oversample}"'
        if self.body in ("convolve", "normalize"):
            taps = " ".join(f"{h:g}" for h in self.response)
            return "Convolver", f'buffer="{taps}" normalize="{str(self.body == "normalize").lower()}"'
        if self.body in self.DELAYS:
            return "Delay", (f'delayTime="{self.delay!r}" maxDelayTime="{self.max_delay!r}" '
                             f'tailTime="{self.tail / RATE}"')
        return "Gain", ""

    def xml(self, name: str) -> str:
        node, fields = self.element()
        enabled = str(self.rule != "disabled").lower()
        stop = f'stopTime="{self.clock.time(self.stop)}"' if self.rule == "tail" else ""
        return with_unused_parts(self.parts, name, (
            f'<AudioDestination DEF="{name}"><{node} DEF="{name}_{node}" gain="{self.gain}" '
            f'enabled="{enabled}" {fields}>{self.pcm(self.planes, stop)}</{node}></AudioDestination>'))

    def rule_at(self, tick: int) -> str:
        return self.rule

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        out = [self.process(plane) for plane in self.planes]
        gains = [self.gain] * self.length
        for s in sends:
            first = (s.tick - self.start) * FRAMES
            if s.field == "Delay.delayTime":
                out = [old[:first] + delayed(plane, s.value * RATE)[first:]
                       for old, plane in zip(out, self.planes)]
                continue
            gains[first:] = [s.value] * (self.length - first)
        if self.rule != "disabled":
            out = [[None if y is None else g * y for g, y in zip(gains, plane)] for plane in out]
        return out[0], out[-1]

    def process(self, x: list[float]) -> Block:
        if self.rule == "disabled" or self.body == "gain":
            return list(x)
        if self.body == "tail":
            heard = (self.stop - self.start) * FRAMES
            end = heard + self.tail
            y = delayed(x[:heard] + [0.0] * (len(x) - heard), self.delay * RATE)
            return y[:end] + [0.0] * (len(y) - end)
        if self.body in self.DELAYS:
            return delayed(x, min(self.delay, self.max_delay) * RATE)
        if self.body == "shape":
            return [shape(v, self.curve) for v in x]
        if self.body == "oversample":
            # The resampling filters are the browser's choice. Let them settle.
            return [None] * (2 * FRAMES) + [shape(v, self.curve) for v in x[2 * FRAMES:]]
        scale = response_scale(self.response, RATE) if self.body == "normalize" else 1.0
        return [scale * y for y in convolved(x, self.response)]

    @property
    def atol(self) -> float:
        return 2e-3 if self.rule == "oversample" else 5e-5


# ------------------------------------------------------- DynamicsCompressor

class CompressorSignal(SignalModel):
    """A loud constant level through a compressor, then a quiet one.

    16.4.11 gives the time to reduce or increase the gain by 10 dB, so the gain
    moves linearly in decibels until it reaches the curve.
    """

    node = "DynamicsCompressor"
    parts = {"Comp": "DynamicsCompressor"}
    start = 2
    ticks = 16
    loud = 10 * FRAMES
    stored = {"Comp.reduction": "SFFloat"}
    covers = ("Comp.threshold", "Comp.ratio", "Comp.attack", "Comp.release", "Comp.knee", "Comp.reduction",
              "Comp.gain")
    rules = {
        "source-start": START,
        "below": Rule("16.4.11", "A level below the threshold is not compressed."),
        "ratio": Rule("16.4.11", "Above the threshold and knee, ratio dB more input gives 1 dB more output."),
        "knee": Rule("16.4.11", "Over knee dB above the threshold the curve bends from no compression to "
                                "ratio: a parabola that meets both lines without a corner.", "reading"),
        "attack": Rule("16.4.11", "The gain falls by 10 dB in attack seconds."),
        "release": Rule("16.4.11", "The gain rises by 10 dB in release seconds."),
        "reduction": Rule("16.4.11", "reduction is the current gain reduction in dB."),
    }

    def configure(self, rng: random.Random) -> None:
        self.level = rng.choice((0.03125, 0.25, 0.5, 1.0))
        self.now = {"threshold": rng.choice((-24.0, -18.0, -10.0)), "ratio": rng.choice((2.0, 4.0, 12.0, 20.0)),
                    "attack": rng.choice((0.003, 0.016, 0.032)), "release": rng.choice((0.01, 0.05, 0.25)),
                    "gain": rng.choice((1.0, 0.5, -1.0)),
                    "knee": rng.choice((0.0, 0.0, 6.0, 12.0, 30.0))}
        if rng.random() < 0.6:
            field, value = rng.choice((("threshold", -20.0), ("ratio", 8.0), ("attack", 0.008),
                                       ("release", 0.025), ("gain", 0.75), ("knee", 9.0)))
            self.sends.append(Send(1, f"Comp.{field}", "SFTime" if field in ("attack", "release")
                                   else "SFFloat", value))
        self.planes = [[self.level] * self.loud + [0.03125] * (self.length - self.loud)]

    def xml(self, name: str) -> str:
        fields = " ".join(f'{k}="{v}"' for k, v in self.now.items())
        return (f'<AudioDestination DEF="{name}"><DynamicsCompressor DEF="{name}_Comp" {fields}>'
                f'{self.pcm(self.planes)}</DynamicsCompressor></AudioDestination>')

    @staticmethod
    def reduction(above: float, knee: float, ratio: float) -> float:
        """How many dB a steady level `above` dB over the threshold loses."""
        if above <= 0:
            return 0.0
        return (1 - 1 / ratio) * (above ** 2 / (2 * knee) if above < knee else above - knee / 2)

    def envelope(self, sends: list[Send]) -> tuple[dict, list[tuple[float, float]]]:
        """The settings, and the reduction in dB before and after each frame."""
        now = self.now | {s.field.removeprefix("Comp."): s.value for s in sends if s.type != ACT}
        down, out = 0.0, []
        for level in self.planes[0]:
            above = 20 * math.log10(level) - now["threshold"]
            target = self.reduction(above, now["knee"], now["ratio"])
            before = down
            down = (min(target, down + 10 / (now["attack"] * RATE)) if target > down
                    else max(target, down - 10 / (now["release"] * RATE)))
            out.append((before, down))
        return now, out

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        now, envelope = self.envelope(sends)
        # The clause does not say whether the gain moves before or after a frame.
        out: Block = [now["gain"] * level * 10 ** (-(a + b) / 40)
                      for level, (a, b) in zip(self.planes[0], envelope)]
        return out, out

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        now, envelope = self.envelope(sends)
        out, _ = self.signal(sends)
        for tick in sorted({s.tick for s in sends if s.field == "samples"}):
            first = (tick - self.start) * FRAMES
            if first < 0:
                p.frames[tick] = [samples_match("", "source-start", [0.0] * FRAMES, [0.0] * FRAMES, 1e-6)]
                continue
            block, moves = out[first:first + FRAMES], envelope[first:first + FRAMES]
            rule = ("release" if moves[0][1] < moves[0][0] else "attack" if moves[0][1] > moves[0][0]
                    else "below" if not moves[0][1] else "knee" if now["knee"] else "ratio")
            step = max(abs(a - b) for a, b in moves)
            atol = 1e-4 + max(map(abs, block)) * (10 ** (step / 40) - 1) * 1.01
            p.frames[tick] = [samples_match("", rule, block, block, atol)]
            if tick + 1 < self.clock.ticks and not step:
                # A block's measurement reaches the scene at the next tick.
                p.store(tick + 1, "Comp.reduction", exact(moves[-1][1], atol=1e-2), "reduction")
        return p


# -------------------------------------------------- OscillatorSource, PeriodicWave

def harmonics(kind: str, count: int) -> list[tuple[float, float]]:
    """Cosine and sine coefficients 1 to count of the built-in waves."""
    out = []
    for n in range(1, count + 1):
        b = {"SINE": 1.0 if n == 1 else 0.0,
             "SQUARE": 2 / (n * math.pi) * (1 - (-1) ** n),
             "SAWTOOTH": (-1) ** (n + 1) * 2 / (n * math.pi),
             "TRIANGLE": 8 * math.sin(n * math.pi / 2) / (math.pi * n) ** 2}[kind]
        out.append((0.0, b))
    return out


def wave_value(terms: Sequence[tuple[float, float]], phase: float) -> float:
    """A Fourier sum at `phase` turns."""
    return sum(a * math.cos(2 * math.pi * k * phase) + b * math.sin(2 * math.pi * k * phase)
               for k, (a, b) in enumerate(terms, 1))


def wave_peak(terms: Sequence[tuple[float, float]], steps: int = 4096) -> float:
    return max(abs(wave_value(terms, i / steps)) for i in range(steps))


class OscillatorSignal(SignalModel):
    """A tone from a built-in or custom PeriodicWave."""

    node = "OscillatorSource"
    parts = {"Tone": "OscillatorSource", "Wave": "PeriodicWave"}
    ticks = 5
    covers = ("Tone.frequency", "Tone.detune", "Tone.gain", "Tone.periodicWave", "Wave.type", "Wave.optionsReal",
              "Wave.optionsImag")
    rules = {
        "source-start": START,
        "sine": Rule("16.4.15", "Without a periodicWave the tone is a sine that starts at phase zero."),
        "built-in": Rule("16.4.16", "SQUARE, SAWTOOTH and TRIANGLE have the Web Audio Fourier "
                                    "coefficients; their common scale is left open.", "reading"),
        "custom": Rule("16.4.16", "CUSTOM sums the cosine terms of optionsReal and the sine terms of "
                                  "optionsImag, without the first of each, scaled to a peak of 1."),
    }

    def configure(self, rng: random.Random) -> None:
        self.frequency = rng.choice((110.0, 440.0, 445.0, 610.0))
        self.detune = rng.choice((0.0, 0.0, 700.0, 1200.0))
        self.gain = rng.choice((1.0, 0.5, -1.0))
        self.kind = rng.choice(("", "SQUARE", "SAWTOOTH", "TRIANGLE", "CUSTOM", "CUSTOM"))
        size = rng.choice((2, 3, 4))    # every harmonic stays below the Nyquist limit
        self.real = [rng.randint(-4, 4) / 4 for _ in range(size)]
        self.imag = [rng.randint(-4, 4) / 4 for _ in range(size)]
        self.imag[1] = 1.0
        self.given = rng.choice(("both", "both", "real", "imag"))
        if self.given == "real":
            self.real[1] = 1.0
        if self.given != "both":
            unused = self.imag if self.given == "real" else self.real
            unused[:] = [0.0] * size
        self.terms = list(zip(self.real, self.imag))[1:]

    def xml(self, name: str) -> str:
        wave = ""
        if self.kind:
            lists = ""
            if self.kind == "CUSTOM":
                for given, field, values in (("real", "optionsReal", self.real),
                                             ("imag", "optionsImag", self.imag)):
                    if self.given in ("both", given):
                        lists += f' {field}="{" ".join(f"{v:g}" for v in values)}"'
            wave = f'<PeriodicWave DEF="{name}_Wave" containerField="periodicWave" type="{self.kind}"{lists}/>'
        return (f'<AudioDestination DEF="{name}"><OscillatorSource DEF="{name}_Tone" '
                f'startTime="{self.clock.time(self.start)}" frequency="{self.frequency}" '
                f'detune="{self.detune}" gain="{self.gain}">{wave}</OscillatorSource></AudioDestination>'
                + ("" if wave else f'<OscillatorSource><PeriodicWave DEF="{name}_Wave" '
                                   'containerField="periodicWave"/></OscillatorSource>'))

    def rule_at(self, tick: int) -> str:
        return {"": "sine", "CUSTOM": "custom"}.get(self.kind, "built-in")

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        pitch = detuned(self.frequency, self.detune)
        if self.kind == "CUSTOM":
            terms, peak = self.terms, wave_peak(self.terms)
        else:
            terms = harmonics(self.kind or "SINE", math.ceil(RATE / 2 / pitch) - 1)
            peak = 1.0
        out: Block = [self.gain * wave_value(terms, n * pitch / RATE) / peak for n in range(self.length)]
        return out, out

    def predict(self, sends: list[Send]) -> Prediction:
        p = super().predict(sends)
        if self.rule_at(self.start) != "built-in":
            return p
        out, _ = self.signal([])
        for tick, checks in p.frames.items():
            if tick >= self.start:
                block = out[(tick - self.start) * FRAMES:][:FRAMES]
                checks[:] = [FrameCheck("", "built-in", f"a multiple of the {self.kind} series",
                                        proportional_to(block, 0.75, 1.0001))]
        return p

    atol = 2e-4


def proportional_to(want: Sequence[float], least: float, most: float):
    """The block is `want` times one factor from least to most."""
    def check(item: dict) -> bool:
        got = item.get("left")
        if got is None or got != item.get("right"):
            return False
        factor = sum(a * b for a, b in zip(got, want)) / sum(b * b for b in want)
        return (least <= factor <= most
                and all(abs(a - factor * b) <= 2e-3 for a, b in zip(got, want)))
    return check


# ------------------------------------------------------------ BufferAudioSource

class BufferPlayback(SignalModel):
    """A ramp played at a rate, with a loop region, at a PCM rate of its own.

    Interpolation between frames is the browser's choice, and every kind
    gives the same value on a ramp. Samples between the last frame before a
    seam and the seam stay open.
    """

    node = "BufferAudioSource"
    parts = {"Clip": "BufferAudioSource"}
    clocks = [(125, 0.0)]
    ticks = 7
    atol = 2e-4
    covers = ("Clip.buffer", "Clip.sampleRate", "Clip.numberOfChannels", "Clip.playbackRate",
              "Clip.detune", "Clip.loop", "Clip.loopStart", "Clip.loopEnd", "Clip.gain",
              "Clip.channelCountMode", "Clip.channelInterpretation")
    rules = {
        "source-start": START,
        "rate": Rule("16.4.5", "The buffer advances sampleRate * playbackRate * 2^(detune / 1200) "
                               "frames a second."),
        "loop": Rule("16.4.5", "A looping buffer plays from its start to loopEnd, then repeats "
                               "loopStart to loopEnd."),
        "loop-end": Rule("16.4.5", "Playback that reaches loopEnd continues at loopStart, so the "
                                   "frame at loopEnd is not heard."),
        "end": Rule("16.4.5", "A buffer that does not loop is silent after its last frame."),
    }

    def configure(self, rng: random.Random) -> None:
        # They say how inputs are mixed, and a source has none.
        self.mixing = rng.choice(("MAX", "CLAMPED_MAX", "EXPLICIT")), rng.choice(("SPEAKERS", "DISCRETE"))
        self.sample_rate = rng.choice((4000, 8000, 16000))
        self.rate = rng.choice((0.5, 1.0, 1.5))
        self.detune = rng.choice((0.0, 0.0, 700.0, 1200.0))
        self.gain = rng.choice((1.0, 0.5, -1.0))
        self.loop = rng.random() < 0.6
        self.frames = rng.choice((128, 256))
        self.channels = rng.choice((1, 2))
        self.loop_start = rng.choice((0, 0, 16, 40)) if self.loop else 0
        self.loop_end = rng.choice((0, 64, 100)) if self.loop else 0

    def ramp(self, channel: int, position: float) -> float:
        return (position / 256 - 0.25) * (1 if channel == 0 else -0.5)

    def xml(self, name: str) -> str:
        pcm = " ".join(f"{self.ramp(c, i):.10g}" for c in range(self.channels) for i in range(self.frames))
        return (f'<AudioDestination DEF="{name}"><BufferAudioSource DEF="{name}_Clip" '
                f'startTime="{self.clock.time(self.start)}" sampleRate="{self.sample_rate}" '
                f'channelCountMode="{self.mixing[0]}" channelInterpretation="{self.mixing[1]}" '
                f'numberOfChannels="{self.channels}" playbackRate="{self.rate}" detune="{self.detune}" '
                f'gain="{self.gain}" loop="{str(self.loop).lower()}" '
                f'loopStart="{self.loop_start / self.sample_rate!r}" '
                f'loopEnd="{self.loop_end / self.sample_rate!r}" buffer="{pcm}"/></AudioDestination>')

    def positions(self) -> list[float | None]:
        """The buffer position of each output sample. None is a seam; -1 is past the end."""
        step = self.sample_rate / RATE * detuned(self.rate, self.detune)
        end = self.loop_end or self.frames
        out: list[float | None] = []
        for n in range(self.length):
            at = n * step
            near = abs(at - round(at)) < 1e-6
            if self.loop and at > end - 1e-6:
                at = self.loop_start + (at - end) % (end - self.loop_start)
                # Rounding decides on which side of the seam a sample falls.
                if at < self.loop_start + 1e-3 and not near:
                    at = -2.0
            last = (end if self.loop else self.frames) - 1
            if at > last + 1e-6 or at == -2.0:
                out.append(-1.0 if not self.loop and at >= self.frames - 1e-6 else None)
            else:
                out.append(at)
        return out

    def seams(self) -> list[int]:
        """The samples that fall exactly on loopEnd."""
        step = self.sample_rate / RATE * detuned(self.rate, self.detune)
        end = self.loop_end or self.frames
        turns = ((n, (n * step - end) / (end - self.loop_start)) for n in range(self.length))
        return [n for n, turn in turns if self.loop and turn > -1e-6 and abs(turn - round(turn)) < 1e-6]

    def predict(self, sends: list[Send]) -> Prediction:
        p = super().predict(sends)
        left, right = self.samples()
        for tick, checks in p.frames.items():
            at = [n - (tick - self.start) * FRAMES for n in self.seams()]
            at = [n for n in at if 0 <= n < FRAMES]
            if tick >= self.start and at:
                sides = []
                for side in (left, right):
                    block = side[(tick - self.start) * FRAMES:][:FRAMES]
                    sides.append([v if n in at else None for n, v in enumerate(block)])
                checks.append(samples_match("", "loop-end", *sides, self.atol))
        return p

    def rule_at(self, tick: int) -> str:
        block = self.positions()[(tick - self.start) * FRAMES:][:FRAMES]
        if self.loop:
            return "loop"
        return "end" if block[0] == -1.0 else "rate"

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        out = self.samples()
        for n in self.seams():          # rule loop-end decides these
            out[0][n] = out[1][n] = None
        return out

    def samples(self) -> tuple[Block, Block]:
        at = self.positions()
        out: list[Block] = [[None if p is None else 0.0 if p == -1.0 else self.gain * self.ramp(c, p)
                             for p in at] for c in range(self.channels)]
        return list(out[0]), list(out[-1])


# ------------------------------------------------------------ channel nodes

HALF = math.sqrt(0.5)

# Rows give each output channel as weights of the inputs, in the channel orders
# L R / L R SL SR / L R C LFE SL SR.
SPEAKER_MIX: dict[tuple[int, int], list[list[float]]] = {
    (1, 2): [[1], [1]],
    (1, 4): [[1], [1], [0], [0]],
    (1, 6): [[0], [0], [1], [0], [0], [0]],
    (2, 4): [[1, 0], [0, 1], [0, 0], [0, 0]],
    (2, 6): [[1, 0], [0, 1], [0, 0], [0, 0], [0, 0], [0, 0]],
    (4, 6): [[1, 0, 0, 0], [0, 1, 0, 0], [0] * 4, [0] * 4, [0, 0, 1, 0], [0, 0, 0, 1]],
    (2, 1): [[0.5, 0.5]],
    (4, 1): [[0.25] * 4],
    (6, 1): [[HALF, HALF, 1, 0, 0.5, 0.5]],
    (4, 2): [[0.5, 0, 0.5, 0], [0, 0.5, 0, 0.5]],
    (6, 2): [[1, 0, HALF, 0, HALF, 0], [0, 1, HALF, 0, 0, HALF]],
    (6, 4): [[1, 0, HALF, 0, 0, 0], [0, 1, HALF, 0, 0, 0], [0, 0, 0, 0, 1, 0], [0, 0, 0, 0, 0, 1]],
}


def mixed(channels: Sequence[float], width: int, discrete: bool = False) -> list[float]:
    """One frame converted to `width` channels."""
    rows = None if discrete else SPEAKER_MIX.get((len(channels), width))
    if rows is None:
        return [channels[i] if i < len(channels) else 0.0 for i in range(width)]
    return [sum(w * c for w, c in zip(row, channels)) for row in rows]


class ChannelSignal(SignalModel):
    """Constant channels through a mixer, merger, selector or splitter."""

    node = "ChannelMerger"
    parts = {"Mixer": "Gain", "Merger": "ChannelMerger", "Selector": "ChannelSelector",
             "Splitter": "ChannelSplitter"}
    ticks = 3
    covers = ("Mixer.channelInterpretation", "Mixer.channelCountMode", "Selector.channelSelection",
              "Selector.gain", "Merger.children", "Merger.gain", "Splitter.outputs", "Splitter.gain")
    rules = {
        "source-start": START,
        "speakers": Rule("16.2.5", "SPEAKERS mixes mono, stereo, quad and 5.1 by the standard equations."),
        "discrete": Rule("16.2.5", "DISCRETE copies channels one to one, dropping extra inputs and "
                                   "leaving extra outputs silent."),
        "merger": Rule("16.4.6", "Each child is mixed to mono and fills the output channel of its "
                                 "position (finding SOUND-MERGER-OUTPUT-WORDING).", "reading"),
        "selector": Rule("16.4.7", "The selector outputs the channel at the zero-based channelSelection."),
        "splitter": Rule("16.4.8", "Each entry of outputs receives the channel at its position."),
    }

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice([r for r in self.rules if r != "source-start"])
        self.gain = rng.choice((1.0, -0.5))
        # Distinct values show which channel reached which place.
        self.inputs = [[rng.randint(1, 31) / 64 for _ in range(rng.choice((1, 2, 4, 6)))]
                       for _ in range(2)]
        self.pick = rng.randrange(6)
        self.width = max(len(c) for c in self.inputs)

    def xml(self, name: str) -> str:
        pcm = [self.pcm([[v] * self.length for v in planes]) for planes in self.inputs]
        select = (f'<ChannelSelector DEF="{name}_Selector" channelSelection="{self.pick}" '
                  f'gain="{self.gain if self.rule == "selector" else 1.0}">%s</ChannelSelector>')
        mixer = (f'<Gain DEF="{name}_Mixer" channelInterpretation='
                 f'"{"DISCRETE" if self.rule == "discrete" else "SPEAKERS"}">{"".join(pcm)}</Gain>')
        if self.rule in ("speakers", "discrete", "selector"):
            body = select % mixer
        elif self.rule == "merger":
            body = select % f'<ChannelMerger DEF="{name}_Merger" gain="{self.gain}">{"".join(pcm)}</ChannelMerger>'
        else:
            body = (f'<ChannelMerger DEF="{name}_Merger"><Gain USE="{name}_Out1"/><Gain USE="{name}_Out0"/>'
                    f'</ChannelMerger>')
        body = f'<AudioDestination DEF="{name}">{body}</AudioDestination>'
        if self.rule == "splitter":
            # Two outputs of one splitter, recombined left and right.
            outs = "".join(f'<Gain DEF="{name}_Out{i}" containerField="outputs"/>' for i in range(2))
            body = (f'<ChannelSplitter DEF="{name}_Splitter" gain="{self.gain}">{outs}{pcm[0]}'
                    f'</ChannelSplitter>{body}')
        return with_unused_parts(self.parts, name, body)

    def rule_at(self, tick: int) -> str:
        return self.rule

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        first, second = self.inputs
        if self.rule == "splitter":
            left, right = (self.gain * (first[i] if i < len(first) else 0.0) for i in (1, 0))
            return [left] * self.length, [right] * self.length
        if self.rule == "merger":
            bus = [self.gain * mixed(c, 1)[0] if len(c) > 1 else self.gain * c[0] for c in self.inputs]
        else:
            discrete = self.rule == "discrete"
            bus = [a + b for a, b in zip(*(c if len(c) == self.width else mixed(c, self.width, discrete)
                                           for c in (first, second)))]
        value = bus[self.pick] if self.pick < len(bus) else 0.0
        if self.rule == "selector":
            value *= self.gain
        return [value] * self.length, [value] * self.length


MODELS = [BiquadFilterSignal, ProcessorSignal, CompressorSignal, OscillatorSignal, BufferPlayback,
          ChannelSignal]
