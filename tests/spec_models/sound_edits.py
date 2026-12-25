"""Audio nodes changed while they play, and what oversampling removes (clause 16).

BufferLoopChange plays a ramp whose every sample names its frame, and changes the
loop fields ahead of the playhead. OversampledTone sends a sine through the
WaveShaper curve 4x^3 - 3x, which turns it into its third harmonic alone: a tone
too high for the output's sample rate.
"""

from __future__ import annotations

import math
import random

from .framework import Prediction, Rule, Send, FrameCheck
from .sound_signals import FRAMES, RATE, START, Block, SignalModel


class BufferLoopChange(SignalModel):
    """One sample of the buffer per sample of output, so every value is exact."""

    node = "BufferAudioSource"
    further = True
    parts = {"Clip": "BufferAudioSource"}
    clocks = [(125, 0.0)]
    ticks = 9
    covers = ("Clip.loop", "Clip.loopStart", "Clip.loopEnd")
    CHANGE = 4
    SIZE = 300
    rules = {
        "source-start": START,
        "unchanged": Rule("16.4.5", "Until a change the loop repeats loopStart to loopEnd."),
        "loop-end": Rule("16.4.5", "Playback turns back at the loopEnd that holds when it gets there."),
        "loop-start": Rule("16.4.5", "Playback turns back to the loopStart that holds at that time."),
        "loop-off": Rule("16.4.5", "After loop is set FALSE the buffer plays on to its end, then is silent."),
        "loop-on": Rule("16.4.5", "After loop is set TRUE playback repeats from the next time it reaches "
                        "loopEnd."),
    }

    def configure(self, rng: random.Random) -> None:
        self.rule = rng.choice([r for r in self.rules if r not in ("source-start", "unchanged")])
        self.fields = {"loop": self.rule != "loop-on", "loopStart": rng.choice((0, 24)),
                       "loopEnd": rng.choice((220, 260))}
        field, value = {"loop-end": ("loopEnd", rng.choice((205, 240, 280))),
                        "loop-start": ("loopStart", rng.choice((8, 100))),
                        "loop-off": ("loop", False), "loop-on": ("loop", True)}[self.rule]
        kind = "SFBool" if field == "loop" else "SFTime"
        self.sends.append(Send(self.CHANGE, f"Clip.set_{field}", kind,
                               value if field == "loop" else value / RATE))

    @staticmethod
    def level(frame: int) -> float:
        return (frame + 1) / 512

    def xml(self, name: str) -> str:
        f = self.fields
        pcm = " ".join(f"{self.level(i):g}" for i in range(self.SIZE))
        return (f'<AudioDestination DEF="{name}"><BufferAudioSource DEF="{name}_Clip" '
                f'startTime="{self.clock.time(self.start)}" sampleRate="{RATE}" numberOfChannels="1" '
                f'loop="{str(f["loop"]).lower()}" loopStart="{f["loopStart"] / RATE!r}" '
                f'loopEnd="{f["loopEnd"] / RATE!r}" buffer="{pcm}"/></AudioDestination>')

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        now, at, out = dict(self.fields), 0, []
        for n in range(self.length):
            if n == (self.CHANGE - self.start) * FRAMES:
                for s in sends:
                    field = s.field.removeprefix("Clip.set_")
                    now[field] = s.value if field == "loop" else round(s.value * RATE)
            if now["loop"] and at >= now["loopEnd"]:
                at = now["loopStart"]
            out.append(self.level(at) if at < self.SIZE else 0.0)
            at += 1
        return out, out

    def rule_at(self, tick: int) -> str:
        return "unchanged" if tick < self.CHANGE else self.rule


class OversampledTone(SignalModel):
    node = "WaveShaper"
    further = True
    parts = {"Shape": "WaveShaper"}
    clocks = [(125, 0.0)]
    ticks = 7
    covers = ("Shape.curve", "Shape.oversample")
    rules = {
        "source-start": START,
        "folded": Rule("16.4.21", "Without oversampling each sample is shaped by itself, so a harmonic above "
                       "half the sample rate comes back as a lower tone."),
        "removed": Rule("16.4.21", "Shaping at 2X or 4X the rate removes a harmonic above half the sample "
                        "rate, for the most part.", "reading"),
    }
    STEPS = 512

    def configure(self, rng: random.Random) -> None:
        self.oversample = rng.choice(("NONE", "2X", "4X"))
        self.cycles = rng.choice((14, 15, 16)) # in 64 frames: 1750 to 2000 Hz, whose third harmonic is above 5 kHz
        self.phase = rng.choice((0.1, 0.2, 0.35))
        self.gain = rng.choice((1.0, -0.5))
        self.planes = [[math.sin(2 * math.pi * (self.cycles * n / FRAMES + self.phase))
                        for n in range(self.length)]]

    def xml(self, name: str) -> str:
        grid = [2 * i / self.STEPS - 1 for i in range(self.STEPS + 1)]
        curve = " ".join(f"{4 * x ** 3 - 3 * x:.9g}" for x in grid)
        return (f'<AudioDestination DEF="{name}"><WaveShaper DEF="{name}_Shape" curve="{curve}" '
                f'oversample="{self.oversample}" gain="{self.gain}">{self.pcm(self.planes)}'
                '</WaveShaper></AudioDestination>')

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        out: Block = [self.gain * (4 * x ** 3 - 3 * x) for x in self.planes[0]]
        return out, out

    # The curve is drawn between points 1/256 apart, on which a cubic is off by up to 5e-5.
    atol = 2e-4

    def rule_at(self, tick: int) -> str:
        return "folded"

    def predict(self, sends: list[Send]) -> Prediction:
        p = super().predict(sends)
        if self.oversample == "NONE":
            return p
        bound = 0.1 * abs(self.gain)

        def quiet(item: dict) -> bool | None:
            sides = item.get("left"), item.get("right")
            return None not in sides and all(abs(v) <= bound for side in sides for v in side)

        for tick in list(p.frames):
            if tick >= self.start:
                del p.frames[tick]
            if tick > self.start + 1:      # the filter has settled
                p.frames[tick] = [FrameCheck("", "removed", f"no sample above {bound}", quiet)]
        return p


MODELS = [BufferLoopChange, OversampledTone]
