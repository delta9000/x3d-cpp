"""What an Analyser reports, and how wide buses reach two speakers (clause 16).

The Analyser's four arrays are not X3D fields. 16.4.1 describes them through the
Web Audio AnalyserNode, whose formulas AnalyserSignal evaluates on known
input. DownmixSignal sends constant channels to a stereo output by each path that
converts them: a destination, a processor's channel mode, a merger, and the
two spatial nodes' inputs are in sound_spatial.
"""

from __future__ import annotations

import cmath
import math
import random
from collections.abc import Sequence
from functools import lru_cache

from .framework import FrameCheck, Prediction, Rule, Send, exact
from .sound_signals import FRAMES, START, Block, SignalModel, mixed


def transform(x: Sequence[complex]) -> list[complex]:
    """The discrete Fourier transform of a power of two values, unscaled."""
    n = len(x)
    if n == 1:
        return [complex(x[0])]
    even, odd = transform(x[::2]), transform(x[1::2])
    turned = [cmath.exp(-2j * math.pi * k / n) * o for k, o in enumerate(odd)]
    return [e + o for e, o in zip(even, turned)] + [e - o for e, o in zip(even, turned)]


@lru_cache(maxsize=4096)
def spectrum(window: tuple[float, ...]) -> tuple[float, ...]:
    """The magnitudes of a Blackman-windowed block, scaled by its length."""
    n = len(window)
    shaped = [x * (0.42 - 0.5 * math.cos(2 * math.pi * i / n) + 0.08 * math.cos(4 * math.pi * i / n))
              for i, x in enumerate(window)]
    return tuple(abs(v) / n for v in transform(shaped)[:n // 2])


def close_list(rule: str, key: str, want: Sequence[float], atol: float, relative: float = 0.0,
               read=float) -> FrameCheck:
    def check(item: dict) -> bool:
        got = item.get(key)
        return got is not None and len(got) == len(want) and all(
            abs(read(a) - e) <= atol + relative * abs(e) for a, e in zip(got, want))
    return FrameCheck("Meter", rule, f"{key} {[round(v, 5) for v in want[:4]]}...", check)


def byte_list(rule: str, key: str, want: Sequence[float], slack: float) -> FrameCheck:
    """`want` rounded down into 0 to 255. Rounding may decide within `slack` of a step."""
    def byte(v: float) -> int:
        return math.floor(min(max(v, 0.0), 255.0))

    def check(item: dict) -> bool:
        got = item.get(key)
        return got is not None and len(got) == len(want) and all(
            byte(e - slack) <= a <= byte(e + slack) for a, e in zip(got, want))
    return FrameCheck("Meter", rule, f"{key} {[byte(v) for v in want[:4]]}...", check)


def magnitude(decibels: float | None) -> float:
    """A bin of the runner's frequency data, where silence is null."""
    return 0.0 if decibels is None else 10 ** (decibels / 20)


def scaled_decibels(size: float, low: float, high: float) -> float:
    level = 20 * math.log10(size) if size > 0 else -math.inf
    return 255 * (level - low) / (high - low)


class AnalyserSignal(SignalModel):
    """Noise through an Analyser, in one to six channels."""

    node = "Analyser"
    parts = {"Meter": "Analyser"}
    ticks = 8
    stored = {"Meter.frequencyBinCount": "SFInt32"}
    covers = ("Meter.fftSize", "Meter.frequencyBinCount", "Meter.minDecibels", "Meter.maxDecibels",
              "Meter.smoothingTimeConstant", "Meter.gain", "Meter.stopTime")
    rules = {
        "source-start": START,
        "unchanged": Rule("16.4.1", "The input reaches the output without any change, whatever the "
                                    "Analyser's gain and timing."),
        "time": Rule("16.4.1", "The time data are the last fftSize samples, oldest first."),
        "mono": Rule("16.4.1", "Several channels are mixed to mono by the speaker equations, whatever "
                               "the Analyser's own channel settings."),
        "gain": Rule("16.4.1", "gain scales the analysed samples (finding "
                               "SOUND-ANALYSER-TIMING-AND-GAIN).", "reading"),
        "stopped": Rule("16.4.1", "A stopped Analyser keeps its last analysis (finding "
                                  "SOUND-ANALYSER-TIMING-AND-GAIN).", "reading"),
        "time-bytes": Rule("16.4.1", "A time byte is 128 (1 + x), rounded down and held in 0 to 255."),
        "frequency": Rule("16.4.1", "The frequency data are the decibels of the Blackman-windowed "
                                    "transform's magnitudes."),
        "smoothing": Rule("16.4.1", "smoothingTimeConstant averages each magnitude with the last "
                                    "analysis; a rendered block is one analysis.", "reading"),
        "bytes": Rule("16.4.1", "minDecibels to maxDecibels span the bytes 0 to 255, and levels "
                                "outside are held."),
        "resize": Rule("16.4.1", "A new fftSize looks back over samples already received and starts "
                                 "smoothing afresh."),
        "bin-count": Rule("16.4.1", "frequencyBinCount is half of fftSize."),
    }

    def configure(self, rng: random.Random) -> None:
        self.draw_input(rng, rng.choice((1, 1, 2, 4, 6)), rng.choice((0.25, 1.0)))
        self.size = rng.choice((32, 64, 128, 256))
        self.resized = None
        if rng.random() < 0.5:
            self.resized = rng.choice([n for n in (32, 128, 512) if n != self.size])
            self.sends.append(Send(4, "Meter.fftSize", "SFInt32", self.resized))
        self.low, self.high = rng.choice(((-100.0, -30.0), (-60.0, 0.0), (-45.0, -20.0)))
        self.smoothing = rng.choice((0.0, 0.0, 0.5, 0.8))
        self.gain = rng.choice((1.0, 1.0, 0.5, -2.0))
        self.stop = rng.choice((self.clock.ticks, self.clock.ticks, 5))
        self.settings = rng.choice(("", 'channelInterpretation="DISCRETE"', 'channelCountMode="CLAMPED_MAX"'))
        if len(self.planes) > 2 and "CLAMPED" in self.settings:
            self.settings = ""      # the node's own mix would come first

    def xml(self, name: str) -> str:
        stop = f'stopTime="{self.clock.time(self.stop)}"' if self.stop < self.clock.ticks else ""
        return (f'<AudioDestination DEF="{name}"><Analyser DEF="{name}_Meter" fftSize="{self.size}" '
                f'minDecibels="{self.low}" maxDecibels="{self.high}" gain="{self.gain}" '
                f'smoothingTimeConstant="{self.smoothing}" {stop} {self.settings}>'
                f'{self.pcm(self.planes)}</Analyser></AudioDestination>')

    def rule_at(self, tick: int) -> str:
        return "unchanged"

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        frames = [mixed(f, 2) if len(f) > 2 else (f[0], f[-1]) for f in zip(*self.planes)]
        return [f[0] for f in frames], [f[1] for f in frames]

    def predict(self, sends: list[Send]) -> Prediction:
        p = super().predict(sends)
        width = len(self.planes)
        heard = [0.0] * (512 + self.start * FRAMES) + [
            self.gain * (mixed(f, 1)[0] if width > 1 else f[0]) for f in zip(*self.planes)]
        size, smooth, resized = self.size, [0.0] * (self.size // 2), False
        source = "gain" if self.gain != 1 else "mono" if width > 1 else "time"
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field == "Meter.fftSize" and s.value != size:
                    size, smooth, resized = s.value, [0.0] * (s.value // 2), True
            if tick < self.stop:
                end = 512 + (tick + 1) * FRAMES
                window = tuple(heard[end - size:end])
                smooth = [self.smoothing * old + (1 - self.smoothing) * new
                          for old, new in zip(smooth, spectrum(window))]
                snapshot = window, tuple(smooth), size, resized
                time_rule = "resize" if resized else source
                bins = "resize" if resized else "smoothing" if self.smoothing else "frequency"
                if tick + 1 < self.clock.ticks:
                    # A block's measurement reaches the scene at the next tick.
                    p.store(tick + 1, "Meter.frequencyBinCount", exact(size // 2), "bin-count")
            else:
                time_rule = bins = "stopped"
            window, magnitudes, _, _ = snapshot
            if tick not in p.frames:
                continue
            p.frames[tick] += [
                close_list(time_rule, "timeDomain", window, 3e-6, 1e-5),
                byte_list("time-bytes", "byteTimeDomain", [128 * (1 + x) for x in window], 1e-4),
                close_list(bins, "frequency", magnitudes, 1e-7, 5e-5, magnitude),
                byte_list("bytes", "byteFrequency",
                          [scaled_decibels(m, self.low, self.high) for m in magnitudes], 0.01),
            ]
        return p


class DownmixSignal(SignalModel):
    """Constant channels, mixed down to the two speakers in one of several places."""

    node = "Gain"
    parts = {"Bus": "Gain", "Left": "Gain", "Right": "Gain"}
    ticks = 3
    covers = ("maxChannelCount", "channelInterpretation", "channelCountMode", "gain",
              "Bus.channelCountMode", "Bus.channelInterpretation")
    rules = {
        "source-start": START,
        "stereo": Rule("16.2.5", "Quad and 5.1 reach two speakers by the speaker down-mix equations."),
        "mono": Rule("16.2.5", "Stereo, quad and 5.1 mix to one channel by the speaker down-mix "
                               "equations, as at the input of a merger."),
        "quad": Rule("16.4.3", "A destination that supports four channels first mixes 5.1 to quad; "
                               "two speakers then hear the quad down-mix.", "reading"),
        "dropped": Rule("16.2.5", "DISCRETE keeps the first channels and drops the rest."),
        "limited": Rule("16.2.5", "CLAMPED_MAX and EXPLICIT mix to channelCount, which is 2."),
        "gain": Rule("16.3.2", "A destination's gain is a linear factor on its output."),
    }

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice([r for r in self.rules if r != "source-start"])
        self.width = 6 if self.rule == "quad" else rng.choice((2, 4, 6) if self.rule == "mono" else (4, 6))
        self.channels = [rng.randint(1, 31) / 64 for _ in range(self.width)]
        self.other = [rng.randint(1, 31) / 64 for _ in range(rng.choice((2, 4, 6)))]
        self.gain = rng.choice((0.5, -1.0, 2.0)) if self.rule == "gain" else 1.0
        self.mode = rng.choice(("CLAMPED_MAX", "EXPLICIT"))
        self.order = "DISCRETE" if self.rule == "dropped" else "SPEAKERS"
        # The same loss of channels at the destination, or in a processor before it.
        self.early = self.rule == "limited" or (self.rule == "dropped" and rng.random() < 0.5)
        self.limit = rng.choice(("SPEAKERS", "DISCRETE")) if self.rule == "limited" else self.order

    def xml(self, name: str) -> str:
        sources = [self.pcm([[v] * self.length for v in c]) for c in (self.channels, self.other)]
        unused = f'<Gain DEF="{name}_Left"/><Gain DEF="{name}_Right"/>'
        if self.rule == "mono":
            body = (f'<ChannelMerger><Gain DEF="{name}_Left">{sources[0]}</Gain>'
                    f'<Gain DEF="{name}_Right">{sources[1]}</Gain></ChannelMerger><Gain DEF="{name}_Bus"/>')
            unused = ""
        else:
            limits = f'channelCountMode="{self.mode}" channelInterpretation="{self.limit}"' if self.early else ""
            body = f'<Gain DEF="{name}_Bus" {limits}>{sources[0]}</Gain>'
        most = 4 if self.rule == "quad" else 2
        return (f'<AudioDestination DEF="{name}" maxChannelCount="{most}" gain="{self.gain}" '
                f'channelInterpretation="{self.order}">{body}</AudioDestination>{unused}')

    def rule_at(self, tick: int) -> str:
        return self.rule

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        if self.rule == "mono":
            left, right = mixed(self.channels, 1)[0], mixed(self.other, 1)[0]
        elif self.rule == "quad":
            left, right = mixed(mixed(self.channels, 4), 2)
        else:
            left, right = mixed(self.channels, 2, self.limit == "DISCRETE")
        return [self.gain * left] * self.length, [self.gain * right] * self.length


MODELS = [AnalyserSignal, DownmixSignal]
