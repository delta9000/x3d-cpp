"""What plays into an audio graph, and which emitters are heard (clause 16).

ChildrenEdit changes the children of a destination, a ChannelSplitter, a Sound or a SpatialSound
while constant sources play into it. LiveInput plays devices of known constant channels, which the
scene runner opens by their names, through StreamAudioSource and MicrophoneSource into an
AudioDestination and a StreamAudioDestination. VoiceLimit gives the browser fewer voices than
there are emitters. MovieSound gives a Sound one of two movies as its source. FileSound plays constant files, and ListenerSwitch turns a listener on and off.
"""

from __future__ import annotations

import io
import math
import struct
import wave

from .framework import ANY, MAY, FrameCheck, Prediction, Rule, Send, act, exact
from .sound_signals import FRAMES, RATE, SignalModel, samples_match
from .url_media import movie

LEVELS = {"A": 0.125, "B": 0.25, "C": 0.5}
SECONDS = f'sampleRate="{RATE}" numberOfChannels="1" loop="true"'


def constant(name, part, level):
    """A looping buffer of one value."""
    return f'<BufferAudioSource DEF="{name}_{part}" {SECONDS} buffer="{" ".join([str(level)] * FRAMES)}"/>'


class GraphModel(SignalModel):
    """Checks a constant block for each destination at each tick."""

    further = True
    ticks = 12
    clocks = [(125, 0.0), (125, 8.0)]

    def level_at(self, p, tick, sub, rule, sides):
        left, right = ([side] * FRAMES for side in sides)
        p.frames.setdefault(tick, []).append(samples_match(sub, rule, left, right, 1e-4))


class ChildrenEdit(GraphModel):
    """Constant sources that come and go as children."""

    rules = {
        "mix": Rule("16.4.17", "The inputs that children lists are mixed together."),
        "edit": Rule("16.4.17", "A new children list takes effect at once: sources it leaves out are not heard, "
                     "and those it adds are."),
    }
    share = 1.0
    holder = "<{tag} DEF='{name}'>{inside}</{tag}>"

    def configure(self, rng):
        def some():
            return tuple(sorted(rng.sample("ABC", rng.randrange(4))))
        self.first = some()
        for tick in sorted(rng.sample(range(2, self.ticks), 3)):
            self.sends.append(act(tick, "send {name}" + self.place + ".children "
                                  + (" ".join("{name}_" + x for x in some()) or "NULL")))

    def xml(self, name):
        inside = "".join(f'<BufferAudioSource USE="{name}_{x}" containerField="children"/>' for x in self.first)
        rest = "".join(constant(name, x, level) for x, level in LEVELS.items())
        return (f'<Group DEF="{name}_All"><AudioDestination enabled="false">{rest}</AudioDestination>'
                + self.holder.format(name=name, inside=inside, tag=self.node) + "</Group>")

    def predict(self, sends):
        p = Prediction()
        now, rule = self.first, "mix"
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and ".children " in s.value:
                    now = tuple(word[-1] for word in s.value.split()[2:] if word != "NULL")
                    rule = "edit"
            if any(s.tick == tick and s.field == "samples" for s in sends):
                self.level_at(p, tick, "", rule, [self.share * sum(LEVELS[x] for x in now)] * 2)
        return p


def children_edit(node, holder=ChildrenEdit.holder, place=""):
    root = "AudioDestination" if place else node
    parts = {place[1:]: node} if place else {}
    return type(node + "Children", (ChildrenEdit,), {
        "node": node, "root": root, "parts": parts, "place": place, "holder": holder,
        # An emitter gives the middle to both speakers with equal power.
        "share": math.sqrt(0.5) if node.endswith("Sound") else 1.0,
        "covers": (f"{place[1:]}.children" if place else "children",), "__module__": __name__,
        "__doc__": f"{ChildrenEdit.__doc__[:-1]} of {'an' if node[0] == 'A' else 'a'} {node}."})


class LiveInput(GraphModel):
    """Devices that play into two destinations."""

    node = "StreamAudioSource"
    root = "Group"
    parts = {"Line": "StreamAudioSource", "Mic": "MicrophoneSource", "Out": "AudioDestination",
             "Tape": "StreamAudioDestination"}
    outputs = {"Tape.isActive": "SFBool"}
    stored = {"Line.channelCount": "SFInt32", "Tape.isActive": "SFBool", "Tape.channelCount": "SFInt32"}
    covers = ("Out.mediaDeviceID", "Tape.streamIdentifier", "Line.streamIdentifier", "Line.enabled", "Line.gain", "Line.channelCount", "Mic.mediaDeviceID",
              "Mic.enabled", "Mic.gain", "Tape.children", "Tape.enabled", "Tape.gain", "Tape.isActive",
              "Tape.channelCount")
    rules = {
        "device": Rule("16.4.20", "A source plays the device that streamIdentifier or mediaDeviceID names, times "
                       "its gain."),
        "none": Rule("16.4.20", "A source whose device is not there is silent.", "reading"),
        "muted": Rule("16.3.3", "A disabled source plays nothing."),
        "count": Rule("16.3.3", "channelCount is the number of channels of the stream, and of a destination's widest "
                      "input."),
        "tape": Rule("16.3.2", "A StreamAudioDestination gives the mix of its children, times its gain, to its "
                     "stream."),
        "named": Rule("16.4.3", "An AudioDestination plays on the device that mediaDeviceID names, and a "
                      "StreamAudioDestination to the stream that streamIdentifier names."),
        "tape-off": Rule("16.3.2", "A disabled destination is silent and not active."),
    }
    DEVICES = ("0.25 -0.125", "0.5", "0.125 0.375", "elsewhere")

    def configure(self, rng):
        self.now = {"Line": rng.choice(self.DEVICES), "Mic": rng.choice(self.DEVICES),
                    "Line.enabled": rng.random() < 0.8, "Mic.enabled": rng.random() < 0.8,
                    "Tape.enabled": rng.random() < 0.8, "Line.gain": rng.choice((1.0, -0.5)),
                    "Mic.gain": rng.choice((1.0, 0.5)), "Tape.gain": rng.choice((1.0, 0.5, -1.0))}
        for tick in sorted(rng.sample(range(2, self.ticks), 5)):
            key = rng.choice(list(self.now))
            if key in ("Line", "Mic"):
                field = "streamIdentifier" if key == "Line" else "mediaDeviceID"
                value = rng.choice(self.DEVICES)
                self.sends.append(Send(tick, f"{key}.{field}", *(("MFString", (value,)) if key == "Line"
                                                                 else ("SFString", value))))
            elif key.endswith("enabled"):
                self.sends.append(Send(tick, key, "SFBool", rng.random() < 0.5))
            else:
                self.sends.append(Send(tick, key, "SFFloat", rng.choice((1.0, 0.25, -0.5))))
        self.names = {"Out.mediaDeviceID": rng.choice(("", "hall")),
                      "Tape.streamIdentifier": rng.choice(((), ("tape",)))}
        self.sends += [Send(rng.randrange(2, self.ticks), "Out.mediaDeviceID", "SFString", rng.choice(("desk", ""))),
                       Send(rng.randrange(2, self.ticks), "Tape.streamIdentifier", "MFString",
                            rng.choice((("x", "y"), ("z",))))]

    def xml(self, name):
        def fields(sub):
            return (f"DEF='{name}_{sub}' gain='{self.now[sub + '.gain']}' "
                    f"enabled='{str(self.now[sub + '.enabled']).lower()}'")
        line = f"<StreamAudioSource {fields('Line')} streamIdentifier='\"{self.now['Line']}\"' {{}}/>"
        mic = f"<MicrophoneSource {fields('Mic')} mediaDeviceID='{self.now['Mic']}' {{}}/>"
        uses = "".join(f'<{self.parts[s]} USE="{name}_{s}" containerField="children"/>' for s in ("Line", "Mic"))
        start = f"startTime='{self.clock.time(1)}'"
        stream = " ".join(f'"{x}"' for x in self.names["Tape.streamIdentifier"])
        return (f'<Group DEF="{name}"><AudioDestination DEF="{name}_Out" '
                f'mediaDeviceID="{self.names["Out.mediaDeviceID"]}">{line.format(start)}{mic.format(start)}'
                f"</AudioDestination><StreamAudioDestination {fields('Tape')} streamIdentifier='{stream}'>{uses}</StreamAudioDestination></Group>")

    @staticmethod
    def channels(device):
        return [] if device == "elsewhere" else [float(x) for x in device.split()]

    def predict(self, sends):
        p = Prediction()
        now, names = dict(self.now), dict(self.names)
        was_on, before = False, None
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field in names:
                    names[s.field] = s.value
                elif s.tick == tick and s.type != "act":
                    sub, _, field = s.field.partition(".")
                    value = s.value[0] if s.type == "MFString" else s.value
                    now[s.field if s.field in now else sub] = value
            mix, rule = [0.0, 0.0], "device"
            for sub in ("Line", "Mic"):
                channels = self.channels(now[sub])
                if not channels:
                    rule = "none"
                elif not now[sub + ".enabled"]:
                    rule = "muted"
                elif tick >= 1:
                    for i in range(2):
                        mix[i] += now[sub + ".gain"] * channels[i % len(channels)]
            if any(s.tick == tick and s.field == "samples" for s in sends):
                self.level_at(p, tick, "Out", rule, mix)
                for key, prop in (("Out.mediaDeviceID", "device"), ("Tape.streamIdentifier", "stream")):
                    want = names[key] if prop == "device" else list(names[key])
                    p.frames[tick].append(FrameCheck(key.partition(".")[0], "named", f"{prop} {want!r}",
                                                     lambda item, prop=prop, want=want: item.get(prop) == want))
                if now["Tape.enabled"]:
                    self.level_at(p, tick, "Tape", "tape", [now["Tape.gain"] * x for x in mix])
                else:
                    self.level_at(p, tick, "Tape", "tape-off", [0.0, 0.0])
            p.emit(tick, "Tape.isActive", ANY, "tape-off", MAY)
            if tick > 1 and not now["Tape.enabled"] and not was_on:
                p.store(tick, "Tape.isActive", exact(False), "tape-off")
            was_on = now["Tape.enabled"]
            counts = [len(self.channels(now[sub])) if now[sub + ".enabled"] else 0 for sub in ("Line", "Mic")]
            state = [now[key] for key in ("Line", "Mic", "Line.enabled", "Mic.enabled")]
            quiet = tick > 2 and state == before       # the counts are those of the last block
            if quiet and counts[0]:
                p.store(tick, "Line.channelCount", exact(counts[0]), "count")
            if quiet and all(counts) and was_on:
                p.store(tick, "Tape.channelCount", exact(max(counts)), "count")
            before = state
        return p


class VoiceLimit(GraphModel):
    """Four emitters at the viewer and too few voices."""

    node = "Sound"
    root = "Group"
    solo = True
    voices = 2
    parts = {"A": "Sound", "B": "SpatialSound", "C": "Sound", "D": "SpatialSound"}
    covers = tuple(f"{sub}.priority" for sub in parts)
    rules = {
        "heard": Rule("16.2.2", "The emitters of highest priority play.", "reading"),
        "dropped": Rule("16.2.2", "Those left when the voices are used up do not.", "reading"),
        "waiting": Rule("16.2.2", "An emitter whose source is not active takes no voice."),
    }

    def configure(self, rng):
        self.priority = dict(zip(self.parts, rng.sample((0.0, 0.125, 0.25, 0.375, 0.5), 4)))
        self.starts = {sub: rng.choice((0, 0, 3, 6)) for sub in self.parts}
        for tick in sorted(rng.sample(range(1, self.ticks), 4)):
            self.sends.append(Send(tick, rng.choice(list(self.parts)) + ".priority", "SFFloat",
                                   rng.randrange(1, 16) / 32 + tick / 1024))     # never a tie

    def xml(self, name):
        def emitter(sub, tag):
            tone = constant(name, sub + "Tone", 0.5).replace("loop=", f"startTime='{self.clock.time(self.starts[sub])}' loop=")
            return (f"<{tag} DEF='{name}_{sub}' location='0 0 10' spatialize='false' "
                    f"priority='{self.priority[sub]}'>{tone}</{tag}>")
        return f'<Group DEF="{name}">' + "".join(emitter(*item) for item in self.parts.items()) + "</Group>"

    def predict(self, sends):
        p = Prediction()
        priority = dict(self.priority)
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field.endswith(".priority"):
                    priority[s.field[0]] = s.value
            if not any(s.tick == tick and s.field == "samples" for s in sends):
                continue
            playing = [sub for sub in priority if tick >= self.starts[sub]]
            heard = sorted(playing, key=priority.get, reverse=True)[:self.voices]
            for sub in self.parts:
                rule = "heard" if sub in heard else "dropped" if sub in playing else "waiting"
                self.level_at(p, tick, sub, rule, [0.5 * math.sqrt(0.5) if sub in heard else 0.0] * 2)
        return p


def constant_wave(level, frames):
    """A 16-bit PCM file of one value."""
    stream = io.BytesIO()
    with wave.open(stream, "wb") as audio:
        audio.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        audio.writeframes(struct.pack("<h", round(level * 32768)) * frames)
    return stream.getvalue()


class FileSound(GraphModel):
    """A looping source that plays one of two files."""

    node = "AudioClip"
    root = "AudioDestination"
    rules = {
        "file": Rule("9.3.2", "The source plays the file that url names, times its gain."),
        "loaded": Rule("9.3.2", "With load FALSE it has nothing to play; when load goes TRUE it plays."),
        "muted": Rule("16.3.3", "Once disabled it plays nothing."),
        "length": Rule("16.4.5", "The length of the buffer is given in sample frames, and its duration is that over "
                       "sampleRate."),
    }
    FILES = {"a": (0.25, 40), "b": (-0.5, 96), "c": (0.125, 64)}

    def configure(self, rng):
        self.first, self.load = rng.choice("abc"), rng.random() < 0.75
        load = self.load
        for tick in sorted(rng.sample(range(2, self.ticks - 1), 4)):
            kind = rng.choice(("url", "url", "load", "gain"))
            if kind == "load":
                load = not load
            self.sends.append({
                "url": lambda: act(tick, f'send {{name}}_Clip.url "{{name}}-{rng.choice("abc")}.wav"'),
                "load": lambda: Send(tick, "Clip.load", "SFBool", load),
                "gain": lambda: Send(tick, "Clip.gain", "SFFloat", rng.choice((1.0, 0.5, -0.25)))}[kind]())
        if rng.random() < 0.4:
            self.sends.append(Send(self.ticks - 1, "Clip.enabled", "SFBool", False))

    def files(self, name):
        return {f"{name}-{x}.wav": constant_wave(*file) for x, file in self.FILES.items()}

    def xml(self, name):
        return (f"<AudioDestination DEF='{name}'><{self.node} DEF='{name}_Clip' loop='true' "
                f"url='\"{name}-{self.first}.wav\"' load='{str(self.load).lower()}'/></AudioDestination>")

    def predict(self, sends):
        p = Prediction()
        load, file, gain, enabled, rule = self.load, self.first, 1.0, True, "file"
        since = 0
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick != tick:
                    continue
                if s.field == "send":
                    file, since = s.value[-6], tick
                elif s.field == "Clip.load":
                    load, rule, since = s.value, "loaded", tick
                elif s.field == "Clip.gain":
                    gain = s.value
                elif s.field == "Clip.enabled":
                    enabled, rule = False, "muted"
            level, frames = self.FILES[file]
            if any(s.tick == tick and s.field == "samples" for s in sends) and tick - since > 1:
                heard = gain * level if load and enabled else 0.0
                self.level_at(p, tick, "", rule if load else "loaded", [heard] * 2)
            if self.stored and load and tick - since > 1:
                for field in ("length", "bufferlength"):
                    p.store(tick, "Clip." + field, exact(frames), "length")
                p.store(tick, "Clip.bufferDuration", exact(frames / RATE), "length")
        return p


class MovieSound(GraphModel):
    """A Sound whose source is one of two movies."""

    node = root = "Sound"
    media = True
    parts = {"A": "MovieTexture", "B": "MovieTexture"}
    covers = ("source", "A.gain", "B.gain")
    rules = {
        "source": Rule("16.4.17", "A Sound plays the sound of the movie that its source field holds."),
        "gain": Rule("18.4.2", "The sound of a movie is scaled by its gain, a whole number."),
        "none": Rule("16.4.17", "Without a source it is silent."),
    }
    LEVELS = {"A": 0.125, "B": -0.0625}

    def configure(self, rng):
        self.first = rng.choice("AB")
        self.gain = {sub: rng.choice((1, 2, 0, -1)) for sub in "AB"}
        for tick in sorted(rng.sample(range(5, self.ticks), 4)):
            if rng.random() < 0.5:
                pick = rng.choice(("{name}_A", "{name}_B", "NULL"))
                self.sends.append(act(tick, "send {name}.source " + pick))
            else:
                self.sends.append(Send(tick, rng.choice("AB") + ".gain", "SFInt32", rng.choice((-2, 0, 1, 3))))

    def files(self, name):
        return {f"{name}-{sub}.movie": movie(4.0, sound=level) for sub, level in self.LEVELS.items()}

    def xml(self, name):
        films = "".join(f"""<MovieTexture DEF='{name}_{sub}' containerField='children' loop='true' """
                        f"""gain='{gain}' url='"{name}-{sub}.movie"'/>""" for sub, gain in self.gain.items())
        return (f'<Group><AudioDestination enabled="false">{films}</AudioDestination>'
                f'<Sound DEF="{name}" location="0 0 10" spatialize="false">'
                f'<MovieTexture USE="{name}_{self.first}" containerField="source"/></Sound></Group>')

    def predict(self, sends):
        p = Prediction()
        now, gain, rule = self.first, dict(self.gain), "source"
        for tick in range(self.clock.ticks):
            for s in (s for s in sends if s.tick == tick):
                if s.field == "send":
                    now = s.value[-1] if not s.value.endswith("NULL") else None
                    rule = "source" if now else "none"
                elif s.field in ("A.gain", "B.gain"):
                    gain[s.field[0]] = s.value
                    rule = "gain" if s.field[0] == now else rule
            if tick > 3 and any(s.tick == tick and s.field == "samples" for s in sends):
                level = self.LEVELS[now] * gain[now] * math.sqrt(0.5) if now else 0.0
                self.level_at(p, tick, "", rule, [level] * 2)
        return p


def file_sound(node, stored):
    rules = {k: v for k, v in FileSound.rules.items() if stored or k != "length"}
    return type(node + "File", (FileSound,), {
        "node": node, "parts": {"Clip": node}, "stored": stored, "rules": rules,
        "covers": ("Clip.url", "Clip.load", "Clip.gain", "Clip.enabled", *stored),
        "__module__": __name__, "__doc__": FileSound.__doc__})


class ListenerSwitch(GraphModel):
    """A SpatialSound with a ListenerPointSource beside it and the viewer farther away."""

    node = "SpatialSound"
    root = "Group"
    solo = True
    parts = {"Ear": "ListenerPointSource", "S": "SpatialSound"}
    covers = ("Ear.enabled", "Ear.gain", "Ear.position")
    rules = {
        "listener": Rule("16.4.13", "An enabled ListenerPointSource hears the sound from its own position, times its "
                         "gain.", "reading"),
        "viewer": Rule("16.4.18", "Without one the viewer hears it."),
    }

    def configure(self, rng):
        self.enabled, self.gain = rng.random() < 0.6, rng.choice((1, 2, -1))
        self.place = rng.choice(((3.0, 0.0, 10.0), (0.0, 4.0, 13.0), (0.0, 0.0, -10.0)))
        for tick in sorted(rng.sample(range(2, self.ticks), 3)):
            if rng.random() < 0.6:
                self.sends.append(Send(tick, "Ear.enabled", "SFBool", rng.random() < 0.5))
            else:
                self.sends.append(Send(tick, "Ear.gain", "SFInt32", rng.choice((0, 1, 3))))

    def xml(self, name):
        place = " ".join(map(str, self.place))
        return (f'<Group DEF="{name}"><ListenerPointSource DEF="{name}_Ear" position="{place}" gain="{self.gain}" '
                f'enabled="{str(self.enabled).lower()}"/><SpatialSound DEF="{name}_S" location="{place}" '
                f'spatialize="false">{constant(name, "Tone", 0.25)}</SpatialSound></Group>')

    def predict(self, sends):
        p = Prediction()
        enabled, gain = self.enabled, self.gain
        far = math.dist(self.place, (0.0, 0.0, 10.0))
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field == "Ear.enabled":
                    enabled = s.value
                elif s.tick == tick and s.field == "Ear.gain":
                    gain = s.value
            if any(s.tick == tick and s.field == "samples" for s in sends):
                # At the reference distance of 1 and nearer there is no attenuation.
                level = 0.25 * math.sqrt(0.5) * (gain if enabled else 1 / far)
                self.level_at(p, tick, "S", "listener" if enabled else "viewer", [level] * 2)
        return p


MODELS = [
    children_edit("AudioDestination"), children_edit("StreamAudioDestination"), children_edit("Sound", (
        "<Sound DEF='{name}' location='0 0 10' spatialize='false'>{inside}</Sound>")),
    children_edit("SpatialSound", "<SpatialSound DEF='{name}' location='0 0 10' spatialize='false'>{inside}</SpatialSound>"),
    children_edit("ChannelSplitter", "<AudioDestination DEF='{name}'><ChannelSplitter DEF='{name}_Split'>{inside}"
                  "</ChannelSplitter></AudioDestination>", "_Split"),
    LiveInput, VoiceLimit, ListenerSwitch, MovieSound, file_sound("AudioClip", {}),
    file_sound("BufferAudioSource", {"Clip.length": "SFInt32", "Clip.bufferlength": "SFInt32",
                                     "Clip.bufferDuration": "SFTime"})]
globals().update({model.__name__: model for model in MODELS})      # so that a worker process finds them
