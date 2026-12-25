"""The clock, the bypass and the reported counts that audio nodes share (clause 16).

AudioNodeTimeline puts every time-dependent audio node, each with times of its own,
under one AudioDestination, and gives each start, stop, pause and resume times
in the file and as events (8.2.4.3, 8.2.4.4). DisabledNodeSignal switches a node's
enabled field while a known input plays through it or from it. StoppedProcessorSignal
lets a processor reach its stopTime while its input plays on. ProcessorMixSignal feeds
two buffers of constant channels to one processor and hears one channel of the result.
AudioCounts feeds buffers of one to six channels to one node of each kind.
"""

from __future__ import annotations

import random
from dataclasses import dataclass

from .framework import ANY, MAY, MUST, OPEN, Model, Prediction, Rule, Send, encode, exact, one_of
from .sound_signals import (
    FRAMES,
    RATE,
    START,
    Block,
    SignalModel,
    biquad,
    biquad_coefficients,
    convolved,
    delayed,
    mixed,
    shape,
    with_unused_parts,
)

PROCESSORS = {"Meter": "Analyser", "Filter": "BiquadFilter", "Room": "Convolver", "Echo": "Delay",
              "Squash": "DynamicsCompressor", "Level": "Gain", "Shape": "WaveShaper"}
# AudioClip, which needs a sound file, has a model of its own in sound.py.
SOURCES = {"Buffer": "BufferAudioSource", "Ear": "ListenerPointSource", "Mic": "MicrophoneSource",
           "Tone": "OscillatorSource", "Stream": "StreamAudioSource"}
TIMED = {**PROCESSORS, **SOURCES}
TIMES = ("startTime", "stopTime", "pauseTime", "resumeTime")
REPORTS = {"isActive": "SFBool", "isPaused": "SFBool", "elapsedTime": "SFTime"}


@dataclass
class NodeClock:
    """One node's times and state while its run is predicted."""

    times: dict[str, float]
    active: bool = False
    paused: bool = False
    lost: bool = False
    # The first tick of this run, and the wall time spent paused in it.
    activated: float = 0.0
    paused_at: float = 0.0
    shift: float = 0.0
    shift_ended: float | None = None        # when the last pause ended
    done: bool = False                      # this startTime has had its run

    def stopped(self, now: float) -> bool:
        return self.times["startTime"] < self.times["stopTime"] <= now

    def pausing(self, now: float) -> bool:
        return now >= self.times["pauseTime"] > self.times["resumeTime"]

    def resuming(self, now: float) -> bool:
        return now >= self.times["resumeTime"] > self.times["pauseTime"]


class AudioNodeTimeline(Model):
    """Start, stop, pause, resume and elapsed time of every timed audio node."""

    node = "StreamAudioSource"
    root = "AudioDestination"
    parts = TIMED
    clocks = [(8, 0.0), (8, 8.0), (16, 4096.0)]
    ticks = 40
    audio = True
    outputs = {f"{sub}.{name}": ftype for sub in TIMED for name, ftype in REPORTS.items()}
    stored = {f"{sub}.{name}": "SFTime" for sub in TIMED for name in TIMES} | {
        f"{sub}.{name}": "SFBool" for sub in TIMED for name in ("isActive", "isPaused")}
    covers = tuple(f"{sub}.{name}" for sub in TIMED for name in (*TIMES, *REPORTS))
    rules = {
        "activate": Rule("8.2.4.3", "A node becomes active at the first tick at or after startTime and "
                                    "sends isActive TRUE; one restarted by a new startTime does so again."),
        "stop": Rule("8.2.4.3", "An active node becomes inactive when a stopTime later than startTime is "
                                "reached, or at once when such a time is already past, and sends isActive FALSE."),
        "stop-ignored": Rule("8.2.4.3", "A stopTime at or before startTime never stops the node, and sent to "
                                        "an active node it is not stored."),
        "start-ignored": Rule("8.2.4.3", "A startTime sent to an active node is not stored."),
        "store": Rule("4.4.2.2", "Any other time sent to the node is stored."),
        "endless": Rule("8.2.4.2", "A node without a cycle, or with loop TRUE, runs until stopTime "
                                   "(finding SOUND-NODE-CLOCK).", "reading"),
        "pause": Rule("8.2.4.4", "An active node pauses at the first tick when now >= pauseTime > resumeTime: "
                                 "it stays active, sends isPaused TRUE and no elapsedTime."),
        "resume": Rule("8.2.4.4", "A paused node resumes at the first tick when now >= resumeTime > pauseTime "
                                  "and sends isPaused FALSE."),
        "report": Rule("8.2.4.4", "pauseTime then holds the time of the pause, and resumeTime that of the resume."),
        "elapsed": Rule("8.2.4.2", "Every running tick sends elapsedTime: the time since startTime, or since the "
                                   "tick that activated the node, less the time spent paused.", "reading"),
        "undetermined": Rule("8.2.4.4", "A stop while paused, an activation while the pause condition holds, a "
                                        "report and an input to one field in one tick, and a stopTime moved after "
                                        "the node stopped are not modelled.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        clock = self.clock
        dt = 1.0 / clock.fps
        self.first: dict[str, dict[str, float]] = {}
        for sub in self.parts:
            start = clock.time(rng.randrange(0, 9))
            self.first[sub] = {
                "startTime": start,
                "stopTime": rng.choice((0.0, start, start + rng.randrange(1, 30) * dt)),
                "pauseTime": start + rng.randrange(1, 10) * dt if rng.random() < 0.4 else 0.0,
                "resumeTime": 0.0,
            }
            for k in range(1, clock.ticks):
                if rng.random() > 0.07:
                    continue
                now, step = clock.time(k), rng.randrange(1, 12) * dt
                self.sends.append(Send(k, f"{sub}.{rng.choice(TIMES)}", "SFTime",
                                       rng.choice((now, now + step, now + step, now - step))))

    EXTRA = {"Buffer": f'loop="true" sampleRate="{RATE}" numberOfChannels="1" buffer="0 0.5 0 -0.5"'}

    def xml(self, name: str) -> str:
        nodes = "".join(
            f'<{tag} DEF="{name}_{sub}" {self.EXTRA.get(sub, "")} '
            + " ".join(f'{f}="{encode("SFTime", v)}"' for f, v in self.first[sub].items()) + "/>"
            for sub, tag in self.parts.items())
        return f'<AudioDestination DEF="{name}">{nodes}</AudioDestination>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for sub in self.parts:
            self.run_node(p, sub, {s.tick: s for s in sends if s.field.startswith(sub + ".")})
        return p

    def run_node(self, p: Prediction, sub: str, inputs: dict[int, Send]) -> None:
        node = NodeClock(dict(self.first[sub]))
        times = node.times
        p.initial[f"{sub}.isActive"] = (exact(False), "activate")
        p.initial[f"{sub}.isPaused"] = (exact(False), "pause")
        for k in range(self.clock.ticks):
            now = self.clock.time(k)
            if not node.lost:
                changed = self.pass_time(p, sub, node, k, now)
                send = inputs.get(k)
                if send is not None and not node.lost:
                    self.take_input(p, sub, node, k, now, send, changed)
            if node.lost:
                self.leave_open(p, sub, k)
                continue
            running = node.active and not node.paused
            if running:
                # The tick of a start or a resume may leave the value to the next one.
                elapsed = one_of(now - node.shift - times["startTime"], now - node.shift - node.activated)
                p.emit(k, f"{sub}.elapsedTime", elapsed, "elapsed",
                       MAY if now in (node.activated, node.shift_ended) else MUST)
            p.store(k, f"{sub}.isActive", exact(node.active), self.state_rule(node))
            p.store(k, f"{sub}.isPaused", exact(node.paused), "pause" if node.paused else "resume")

    @staticmethod
    def state_rule(node: NodeClock) -> str:
        if not node.active:
            return "stop" if node.done else "activate"
        if node.paused:
            return "pause"
        return "stop-ignored" if 0 < node.times["stopTime"] <= node.times["startTime"] else "endless"

    def leave_open(self, p: Prediction, sub: str, k: int) -> None:
        """Drop what this tick predicted for the node: its outcome is undetermined."""
        p.events[k] = [out for out in p.events.get(k, []) if not out.field.startswith(sub + ".")]
        for name in [n for n in p.stored.get(k, {}) if n.startswith(sub + ".")]:
            del p.stored[k][name]
        for name in REPORTS:
            p.emit(k, f"{sub}.{name}", ANY, "undetermined", OPEN)

    def activate(self, p: Prediction, sub: str, node: NodeClock, k: int, now: float) -> None:
        if node.pausing(now):
            node.lost = True
            return
        node.active, node.done, node.activated, node.shift = True, True, now, 0.0
        p.emit(k, f"{sub}.isActive", exact(True), "activate")

    def stop(self, p: Prediction, sub: str, node: NodeClock, k: int, now: float) -> None:
        if node.paused or node.pausing(now):
            node.lost = True
            return
        node.active = False
        p.emit(k, f"{sub}.isActive", exact(False), "stop")
        p.emit(k, f"{sub}.elapsedTime", ANY, "elapsed", MAY)     # the final value may come too

    def pause(self, p: Prediction, sub: str, node: NodeClock, k: int, now: float) -> None:
        node.paused, node.paused_at, node.times["pauseTime"] = True, now, now
        p.emit(k, f"{sub}.isPaused", exact(True), "pause")
        p.emit(k, f"{sub}.elapsedTime", ANY, "elapsed", MAY)     # the value it freezes at
        p.store(k, f"{sub}.pauseTime", exact(now), "report")

    def resume(self, p: Prediction, sub: str, node: NodeClock, k: int, now: float) -> None:
        node.paused, node.shift_ended, node.times["resumeTime"] = False, now, now
        node.shift += now - node.paused_at
        p.emit(k, f"{sub}.isPaused", exact(False), "resume")
        p.store(k, f"{sub}.resumeTime", exact(now), "report")

    def pass_time(self, p: Prediction, sub: str, node: NodeClock, k: int, now: float) -> bool:
        """What the clock alone causes; true when the node changed state."""
        if not node.active:
            if node.done or now < node.times["startTime"] or node.stopped(now):
                return False
            self.activate(p, sub, node, k, now)
        elif node.stopped(now):
            self.stop(p, sub, node, k, now)
        elif not node.paused and node.pausing(now):
            self.pause(p, sub, node, k, now)
        elif node.paused and node.resuming(now):
            self.resume(p, sub, node, k, now)
        else:
            return False
        return True

    def take_input(self, p: Prediction, sub: str, node: NodeClock, k: int, now: float, send: Send,
                   changed: bool) -> None:
        name, times = send.field.partition(".")[2], node.times
        if changed:
            node.lost = True
            return
        if node.active and name == "startTime":
            p.store(k, send.field, exact(times[name]), "start-ignored")
            return
        if node.active and name == "stopTime" and send.value <= times["startTime"]:
            p.store(k, send.field, exact(times[name]), "stop-ignored")
            return
        times[name] = send.value
        p.store(k, send.field, exact(send.value), "store")
        if name == "startTime":
            node.done = False
            if now >= send.value and not node.stopped(now):
                self.activate(p, sub, node, k, now)
        elif name == "stopTime":
            if node.active and node.stopped(now):
                self.stop(p, sub, node, k, now)
            elif not node.active and now >= times["startTime"]:
                node.lost = True
        elif node.active and not node.paused and node.pausing(now):
            self.pause(p, sub, node, k, now)
        elif node.active and node.paused and node.resuming(now):
            self.resume(p, sub, node, k, now)


class DisabledNodeSignal(SignalModel):
    """A disabled node: a processor or channel node passes its input on, a source is silent."""

    node = "ChannelSelector"
    root = "AudioDestination"
    parts = {**PROCESSORS, "Pick": "ChannelSelector", "Tone": "OscillatorSource",
             "Buffer": "BufferAudioSource"}
    covers = tuple(f"{sub}.enabled" for sub in parts)
    rules = {
        "source-start": START,
        "bypass": Rule("16.3.4", "With enabled FALSE a processing node passes the signal through unmodified: "
                                 "its gain and its effect do not apply."),
        "channel-bypass": Rule("16.3.1", "With enabled FALSE a channel node passes every channel through."),
        "muted": Rule("16.3.3", "A disabled source plays nothing."),
        "enabled": Rule("16.3.3", "What the node does while enabled is for the other signal models.", "open"),
    }
    # Settings under which each node changes its input.
    SETTINGS = {
        "Meter": 'gain="3"', "Filter": 'type="HIGHPASS" frequency="1500"',
        "Room": 'normalize="false" buffer="0 0.5 0.25"', "Echo": 'delayTime="0.002" maxDelayTime="1" gain="2"',
        "Squash": 'threshold="-40" ratio="12"', "Level": 'gain="-2"', "Shape": 'curve="1 0 -1" gain="3"',
        "Pick": 'channelSelection="1" gain="2"', "Tone": 'frequency="440"', "Buffer": "",
    }

    def configure(self, rng: random.Random) -> None:
        self.sub = rng.choice(list(self.parts))
        self.draw_input(rng, 2, 0.5)
        self.enabled = rng.random() < 0.5
        self.changes = sorted(rng.sample(range(2, self.clock.ticks), rng.choice((1, 2))))
        value = self.enabled
        for k in self.changes:
            value = not value
            self.sends.append(Send(k, f"{self.sub}.enabled", "SFBool", value))

    def xml(self, name: str) -> str:
        tag = self.parts[self.sub]
        attrs = f'DEF="{name}_{self.sub}" enabled="{str(self.enabled).lower()}" {self.SETTINGS[self.sub]}'
        if self.sub == "Tone":
            body = f'<{tag} {attrs} startTime="{self.clock.time(self.start)}"/>'
        elif self.sub == "Buffer":
            body = self.pcm(self.planes, attrs)
        else:
            body = f"<{tag} {attrs}>{self.pcm(self.planes)}</{tag}>"
        return with_unused_parts(self.parts, name, f'<AudioDestination DEF="{name}">{body}</AudioDestination>')

    def enabled_at(self, tick: int, sends: list[Send]) -> bool:
        value = self.enabled
        for s in sends:
            if s.field.endswith(".enabled") and s.tick <= tick:
                value = s.value
        return value

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        sides: tuple[Block, Block] = ([], [])
        silent = self.sub in ("Tone", "Buffer")
        for tick in range(self.start, self.clock.ticks):
            at = slice((tick - self.start) * FRAMES, (tick - self.start + 1) * FRAMES)
            for side, plane in zip(sides, self.planes):
                if self.enabled_at(tick, sends):
                    side += [None] * FRAMES
                else:
                    side += [0.0] * FRAMES if silent else plane[at]
        return sides

    def rule_at(self, tick: int) -> str:
        if self.sub in ("Tone", "Buffer"):
            return "muted"
        return "channel-bypass" if self.sub == "Pick" else "bypass"


class StoppedProcessorSignal(SignalModel):
    """A processor that stops while its input plays on, and its tail.

    The compressor's threshold is above the input, so it passes the signal on."""

    node = "WaveShaper"
    root = "AudioDestination"
    parts = PROCESSORS
    covers = tuple(f"{sub}.{f}" for sub in PROCESSORS for f in ("stopTime", "tailTime"))
    rules = {
        "source-start": START,
        "running": Rule("8.2.4.3", "Until stopTime the processor works on its input."),
        "tail": Rule("16.3.4", "For tailTime seconds after it stops, a processor goes on with silent input "
                               "(finding SND-8).", "reading"),
        "after": Rule("16.3.4", "After its tail a stopped processor gives no signal.", "reading"),
        "no-tail": Rule("16.4.12", "The tailTime of a Gain always counts as zero."),
        "analyser": Rule("16.4.1", "The times of an Analyser do not affect the signal it passes on."),
    }

    def configure(self, rng: random.Random) -> None:
        self.sub = rng.choice(list(self.parts))
        self.draw_input(rng, rng.choice((1, 2)), 0.5)
        self.stop = rng.choice((2, 3, 4))
        self.tail = rng.choice((0, 30, 64, 125, 250))
        self.gain = rng.choice((1.0, -2.0))
        self.delay = rng.choice((10, 100))
        self.response = [rng.randint(-8, 8) / 16 for _ in range(rng.choice((3, 65, 150)))]
        self.response[-1] = 0.5
        self.curve = [0.5, rng.choice((0.25, -0.75)), -0.5]
        self.kind = rng.choice(("LOWPASS", "BANDPASS"))

    def xml(self, name: str) -> str:
        fields = {
            "Meter": "", "Squash": 'threshold="0" knee="0"', "Level": f'gain="{self.gain}"',
            "Filter": f'type="{self.kind}" frequency="300" qualityFactor="4"',
            "Room": f'normalize="false" buffer="{" ".join(map(str, self.response))}"',
            "Echo": f'maxDelayTime="1" delayTime="{self.delay / RATE!r}"',
            "Shape": f'curve="{" ".join(map(str, self.curve))}"',
        }[self.sub]
        tag = self.parts[self.sub]
        return with_unused_parts(self.parts, name, (
            f'<AudioDestination DEF="{name}"><{tag} DEF="{name}_{self.sub}" {fields} '
            f'startTime="{self.clock.time(0)}" stopTime="{self.clock.time(self.stop)}" '
            f'tailTime="{self.tail / RATE!r}">{self.pcm(self.planes)}</{tag}></AudioDestination>'))

    def process(self, x: list[float]) -> Block:
        if self.sub == "Meter":
            return list(x)
        heard = (self.stop - self.start) * FRAMES
        end = heard + (0 if self.sub == "Level" else self.tail)
        x = x[:heard] + [0.0] * (len(x) - heard)
        if self.sub == "Level":
            y: Block = [self.gain * v for v in x]
        elif self.sub == "Filter":
            y = biquad(x, biquad_coefficients(self.kind, 300, 4, 0))
        elif self.sub == "Room":
            y = convolved(x, self.response)
        elif self.sub == "Echo":
            y = delayed(x, self.delay)
        elif self.sub == "Squash":
            y = list(x)
        else:
            y = [shape(v, self.curve) for v in x]
        return y[:end] + [0.0] * (len(y) - end)

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        out = [self.process(plane) for plane in self.planes]
        return out[0], out[-1]

    def rule_at(self, tick: int) -> str:
        if self.sub == "Meter":
            return "analyser" if tick >= self.stop else "running"
        if tick < self.stop:
            return "running"
        if self.sub == "Level":
            return "no-tail"
        return "tail" if (tick - self.stop) * FRAMES < self.tail else "after"


class ProcessorMixSignal(SignalModel):
    """How a processor mixes the channels of its inputs, whichever processor it is."""

    node = "Convolver"
    root = "AudioDestination"
    parts = {**PROCESSORS, "Pick": "ChannelSelector"}
    ticks = 3
    covers = tuple(f"{sub}.{f}" for sub in PROCESSORS
                   for f in ("children", "channelCountMode", "channelInterpretation")) + ("Pick.children",)
    rules = {
        "source-start": START,
        "speakers": Rule("16.2.5", "In mode MAX with SPEAKERS every input is mixed by the speaker equations to "
                                   "the width of the widest, and the inputs are added."),
        "discrete": Rule("16.2.5", "In mode MAX with DISCRETE the channels of every input are copied one to one."),
        "limited": Rule("16.2.5", "CLAMPED_MAX mixes to at most channelCount channels, which is 2, and EXPLICIT "
                                  "to exactly that many."),
        "wide": Rule("16.4.9", "What a Convolver or DynamicsCompressor does with more than two channels is not "
                               "stated, and the Web Audio API allows them two.", "open"),
    }
    # Settings under which each node leaves a constant input as it is.
    NEUTRAL = {"Meter": "", "Filter": 'type="PEAKING" gain="0"', "Room": 'normalize="false" buffer="1"',
               "Echo": 'delayTime="0" maxDelayTime="1"', "Squash": 'threshold="0" ratio="1" knee="0"',
               "Level": "", "Shape": 'curve="-1 0 1"'}

    def configure(self, rng: random.Random) -> None:
        self.sub = rng.choice(list(PROCESSORS))
        self.rule = rng.choice(("speakers", "discrete", "limited"))
        self.mode = rng.choice(("CLAMPED_MAX", "EXPLICIT")) if self.rule == "limited" else "MAX"
        self.discrete = self.rule == "discrete" or (self.rule == "limited" and rng.random() < 0.5)
        self.inputs = [[rng.randint(1, 15) / 64 for _ in range(rng.choice((1, 2, 4, 6)))] for _ in range(2)]
        self.width = max(map(len, self.inputs))
        if self.rule == "limited":
            self.width = 2 if self.mode == "EXPLICIT" else min(self.width, 2)
        self.pick = rng.randrange(max(2, self.width))

    def xml(self, name: str) -> str:
        tag = PROCESSORS[self.sub]
        inputs = "".join(self.pcm([[v] * self.length for v in planes]) for planes in self.inputs)
        return with_unused_parts(self.parts, name, (
            f'<AudioDestination DEF="{name}"><ChannelSelector DEF="{name}_Pick" channelSelection="{self.pick}">'
            f'<{tag} DEF="{name}_{self.sub}" channelCountMode="{self.mode}" '
            f'channelInterpretation="{"DISCRETE" if self.discrete else "SPEAKERS"}" {self.NEUTRAL[self.sub]}>'
            f"{inputs}</{tag}></ChannelSelector></AudioDestination>"))

    @property
    def undecided(self) -> bool:
        return self.sub in ("Room", "Squash") and self.width > 2

    def rule_at(self, tick: int) -> str:
        return "wide" if self.undecided else self.rule

    def signal(self, sends: list[Send]) -> tuple[Block, Block]:
        if self.undecided:
            return [None] * self.length, [None] * self.length
        value = sum((c if len(c) == self.width else mixed(c, self.width, self.discrete))[self.pick]
                    if self.pick < self.width else 0.0 for c in self.inputs)
        return [value] * self.length, [value] * self.length


class AudioCounts(Model):
    """The channel counts nodes report, and the size of an authored buffer."""

    node = "ChannelSplitter"
    root = "AudioDestination"
    parts = {**PROCESSORS, "Splitter": "ChannelSplitter", "Buffer": "BufferAudioSource"}
    clocks = [(125, 0.0), (125, 8.0)]
    ticks = 6
    audio = True
    stored = {f"{sub}.channelCount": "SFInt32" for sub in parts} | {
        "channelCount": "SFInt32", "Buffer.bufferLength": "SFInt32", "Buffer.bufferDuration": "SFTime"}
    covers = tuple(stored)
    rules = {
        "input": Rule("16.2.5", "In mode MAX a playing node uses, and reports, as many channels as its widest "
                                "input.", "reading"),
        "limit": Rule("16.4.3", "A destination uses at most maxChannelCount channels.", "reading"),
        "source": Rule("16.4.5", "A buffer source reports the channels of its buffer.", "reading"),
        "length": Rule("16.4.5", "bufferLength is the length of the data in sample frames."),
        "duration": Rule("16.4.5", "bufferDuration is bufferLength divided by sampleRate."),
    }

    def configure(self, rng: random.Random) -> None:
        self.width = rng.choice((1, 2, 3, 4, 6))
        self.other = rng.choice((1, 2, 4))
        self.most = rng.choice((1, 2, 4, 6))
        self.length = rng.choice((2, 5, 16, 200))
        self.rate = rng.choice((8000, 16000, 44100))

    def source(self, width: int, attrs: str) -> str:
        data = " ".join(["0.25"] * (width * self.length))
        return (f'<BufferAudioSource {attrs} startTime="{self.clock.time(1)}" loop="true" '
                f'sampleRate="{self.rate}" numberOfChannels="{width}" buffer="{data}"/>')

    def xml(self, name: str) -> str:
        first = self.source(self.width, f'DEF="{name}_Buffer"')
        second = self.source(self.other, f'DEF="{name}_Second"')
        again = f'<BufferAudioSource USE="{name}_Buffer"/><BufferAudioSource USE="{name}_Second"/>'
        nodes = "".join(
            f'<{tag} DEF="{name}_{sub}">{again if i else first + second}</{tag}>'
            for i, (sub, tag) in enumerate((s, t) for s, t in self.parts.items() if s != "Buffer"))
        return f'<AudioDestination DEF="{name}" maxChannelCount="{self.most}">{nodes}</AudioDestination>'

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        widest = max(self.width, self.other)
        # A block's counts reach the scene by the tick after it.
        for k in range(3, self.clock.ticks):
            for sub in self.parts:
                if sub != "Buffer":
                    p.store(k, f"{sub}.channelCount", exact(widest), "input")
            p.store(k, "Buffer.channelCount", exact(self.width), "source")
            p.store(k, "channelCount", exact(min(widest, self.most)), "limit")
            p.store(k, "Buffer.bufferLength", exact(self.length), "length")
            p.store(k, "Buffer.bufferDuration", exact(self.length / self.rate), "duration")
        return p


MODELS = [AudioNodeTimeline, DisabledNodeSignal, StoppedProcessorSignal, ProcessorMixSignal, AudioCounts]
