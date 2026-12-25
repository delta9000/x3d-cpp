"""Media that nodes load from a url (ISO/IEC 19775-1 clauses 9.3.2, 16.4.2, 18.4 and 33.4).

UrlRefresh records every fetch of a texture, movie or sound file while autoRefresh,
load and url change. TextureSizes reads what an ImageTexture or ImageTexture3D reports
about the file it loaded. MediaTimeline gives a MovieTexture and an AudioClip the starts,
stops and pauses of the other time-dependent nodes, and MoviePicture follows the
picture a movie shows. The scene runner reads the size, duration and sound of a movie from
a line of text.
"""

from __future__ import annotations

import struct

from .framework import ANY, MAY, NEVER, OPEN, FrameCheck, Model, Prediction, Rule, Send, act, encode, exact
from .sound import pcm_wave
from .sound_timeline import REPORTS, TIMES, AudioNodeTimeline


def dds(width: int, height: int, channels: int, depth: int = 1) -> bytes:
    """An uncompressed DDS image or volume with 1 to 4 channels of 8 bits."""
    luminance = channels < 3
    alpha = channels in (2, 4)
    colour = (0xFF, 0, 0) if luminance else (0xFF, 0xFF00, 0xFF0000)
    mask = 0xFF << 8 * (channels - 1) if alpha else 0
    flags = (0x20000 if luminance else 0x40) | alpha
    header = [124, 0x1007 | (0x800000 if depth > 1 else 0), height, width, width * channels, depth, 0, *[0] * 11,
              32, flags, 0, 8 * channels, *colour, mask,
              0x1000, 0x200000 if depth > 1 else 0, 0, 0, 0]
    texel = bytes((200, 100, 50, 128)[:channels] if channels != 2 else (200, 128))
    return b"DDS " + struct.pack("<31I", *header) + texel * (width * height * depth)


def movie(seconds: float, width: int = 8, height: int = 4, channels: int = 3, sound: float = 0) -> bytes:
    return f"movie {seconds!r} {width} {height} {channels} {float(sound)}".encode()


def urls(name: str, files) -> str:
    return " ".join(f'"{name}-{f}"' for f in files)


FETCHERS = {"ImageTexture": (".dds", dds(2, 2, 3)), "ImageTexture3D": (".dds", dds(2, 2, 3, 2)),
            "MovieTexture": (".movie", movie(1.0)), "AudioClip": (".wav", pcm_wave(0.5, 1, 1, 8000)),
            "BufferAudioSource": (".wav", pcm_wave(0.5, 1, 1, 8000)),
            "InlineGeometry": (".x3d", b'<X3D profile="Interchange" version="4.1"><Scene><Shape><Box/></Shape></Scene></X3D>'),
            "Script": (".js", b"ecmascript: function initialize() {}")}


class UrlRefresh(Model):
    """When a node fetches its file."""

    further = True
    solo = True
    media = audio = True
    ticks = 28
    clocks = [(4, 0.0), (8, 100.0), (8, 4096.0)]
    rules = {
        "load": Rule("9.3.2", "The file is read when load is TRUE, and the next entry of url when one is missing."),
        "refresh": Rule("9.3.2", "The file is read again autoRefresh seconds after each load."),
        "idle": Rule("9.3.2", "Between those times, and with autoRefresh 0, it is not."),
        "limit": Rule("9.3.2", "autoRefreshTimeLimit seconds after the first load the refreshes end.", "reading"),
        "off": Rule("9.3.2", "With load FALSE nothing is read."),
        "change": Rule("9.3.2", "A new url, and load going TRUE, read the file, unless the browser still has it; "
                       "later refreshes count from then."),
    }

    def configure(self, rng):
        self.every = rng.choice((0, 2, 3, 5))
        self.limit = rng.choice((0, 0, 6.5, 11.5))
        self.load = rng.random() < 0.8
        self.missing = rng.random() < 0.3
        # A limit counts from the first load; whether an edit starts it afresh is not said.
        load, url = self.load, "a"
        for tick in sorted(rng.sample(range(3, self.ticks - 2), 0 if self.limit else rng.choice((0, 1, 2, 3)))):
            kind = rng.choice(("load", "url", "url", "autoRefresh"))
            if kind == "load":
                load = not load
                self.sends.append(Send(tick, "set_load", "SFBool", load))
            elif kind == "url":
                url = "b" if url == "a" else "a"
                self.sends.append(act(tick, "send {name}.url " + self.entries("{name}", url)))
            else:       # from which load a new interval counts is not said
                self.sends.append(Send(tick, "set_autoRefresh", "SFTime", 0.0))

    def entries(self, name, letter):
        return urls(name, [f"{letter}-gone{self.suffix}"] * self.missing + [letter + self.suffix])

    def xml(self, name):
        node = (f"<{self.node} DEF='{name}' url='{self.entries(name, 'a')}' load='{str(self.load).lower()}' "
                f"autoRefresh='{self.every / self.clock.fps!r}' "
                f"autoRefreshTimeLimit='{self.limit / self.clock.fps or 3600.0!r}'{{}}/>")
        if self.node == "AudioClip":
            return "<Sound>" + node.format(" containerField='source'") + "</Sound>"
        if self.node == "BufferAudioSource":
            return "<AudioDestination>" + node.format("") + "</AudioDestination>"
        if self.node == "InlineGeometry":
            return "<Shape>" + node.format("") + "</Shape>"
        if self.node == "Script":
            return node.format("")
        return "<Shape><Appearance>" + node.format("") + "</Appearance><Box/></Shape>"

    def files(self, name):
        return {f"{name}-{letter}{self.suffix}": self.content for letter in "ab"}

    def predict(self, sends):
        p = Prediction()
        load, letter, every = self.load, "a", self.every
        due, end, read = 0 if load else None, None, set()
        for tick in range(self.clock.ticks):
            rule, old = "refresh", letter
            edited = due == tick and any(s.tick == tick for s in sends)
            for s in sends:
                if s.tick != tick:
                    continue
                if s.field == "set_autoRefresh":
                    every, due = 0, None
                elif s.field == "set_load" and s.value != load:
                    load, rule = s.value, "change"
                    due = tick if load else None
                elif s.field == "send":
                    new = "b" if f"-b{self.suffix}" in s.value else "a"
                    if new != letter and load:
                        rule, due = "change", tick
                    letter = new
            # An edit in the tick of a refresh may come before the refresh or after it.
            both = {f"{old}{self.suffix}", f"{old}-gone{self.suffix}"} if edited else set()
            if tick == 0:
                rule = "load"
            if end is None and load:
                end = tick + self.limit if self.limit else self.clock.ticks
            if due == tick and tick <= end:
                real, gone = f"{letter}{self.suffix}", f"{letter}-gone{self.suffix}"
                kept = rule == "change" and letter in read
                p.frames[tick] = [FrameCheck("", rule, f"{real} is read{' or still there' * kept}",
                                             self.reads(real, gone, kept, both), "fetched")]
                read.add(letter)
                due = tick + every if every else None
            else:
                rule = "off" if not load else "limit" if due == tick else "idle"
                if due == tick:
                    due = tick + every
                p.frames[tick] = [FrameCheck("", rule, "nothing is read", lambda item, both=both: self.names(item) <= both, "fetched")]
        return p

    @staticmethod
    def names(item):
        return {url.partition("-")[2] for url in item["urls"]}

    @classmethod
    def reads(cls, real, gone, kept, both):
        def check(item):
            got = cls.names(item)
            return None if kept and got <= {gone} | both else real in got and got <= {real, gone} | both
        return check


def refresh(node):
    suffix, content = FETCHERS[node]
    return type(node + "Refresh", (UrlRefresh,), {
        "node": node, "suffix": suffix, "content": content, "covers": ("url", "load", "autoRefresh", "autoRefreshTimeLimit"),
        "__module__": __name__, "__doc__": f"When {'an' if node[0] in 'AI' else 'a'} {node} fetches its file."})


class TextureSizes(Model):
    """What a texture reports of the file it has loaded."""

    further = True
    solo = True
    media = True
    ticks = 16
    clocks = [(8, 0.0), (16, 100.0)]
    outputs = {"width": "SFInt32", "height": "SFInt32", "colorDepth": "SFInt32"}
    rules = {
        "loaded": Rule("18.4.1", "Once a file is loaded, width, height, depth and colorDepth give its size and its "
                       "number of colour channels."),
        "unloaded": Rule("18.4.1", "Before that, and when the file cannot be read, nothing is sent."),
    }

    def configure(self, rng):
        def size():
            return {"width": rng.choice((1, 2, 5, 16)), "height": rng.choice((1, 3, 8)),
                    "colorDepth": rng.randrange(1, 5)} | (
                        {"depth": rng.choice((2, 3, 4))} if "depth" in self.outputs else {})
        self.sizes = [size() for _ in range(3)] + [None]        # the last is a missing file
        self.first, self.load = rng.randrange(4), rng.random() < 0.7
        load = self.load
        for tick in sorted(rng.sample(range(2, 14, 3), rng.choice((1, 2, 3)))):
            if not load or rng.random() < 0.2:
                load = not load
                self.sends.append(Send(tick, "set_load", "SFBool", load))
            else:
                self.sends.append(act(tick, f'send {{name}}.url "{{name}}-{rng.randrange(4)}.dds"'))

    def files(self, name):
        return {f"{name}-{i}.dds": dds(s["width"], s["height"], s["colorDepth"], s.get("depth", 1))
                for i, s in enumerate(self.sizes) if s}

    def xml(self, name):
        return (f"<Shape><Appearance><{self.node} DEF='{name}' url='\"{name}-{self.first}.dds\"' "
                f"load='{str(self.load).lower()}'/></Appearance><Box/></Shape>")

    def predict(self, sends):
        p = Prediction()
        load, url, shown, changed, sent = self.load, self.first, None, 0, False
        for tick in range(self.clock.ticks):
            for s in sends:
                if s.tick == tick and s.field == "set_load":
                    load = s.value
                elif s.tick == tick:
                    url = int(s.value.rpartition("-")[2][0])
            now = url if load else None
            if now != shown:
                shown, changed = now, tick
            size = self.sizes[now] if now is not None else None
            sent = sent or size is not None
            for field in self.outputs:
                if not sent:
                    p.emit(tick, field, ANY, "unloaded", NEVER)
                elif size and tick - changed < 2:   # the report may come one tick after the load
                    p.emit(tick, field, exact(size[field]), "loaded", MAY)
                if size and tick > changed:
                    p.store(tick, field, exact(size[field]), "loaded")
        return p


def sizes(node, *more):
    outputs = TextureSizes.outputs | dict.fromkeys(more, "SFInt32")
    return type(node + "Sizes", (TextureSizes,), {
        "node": node, "outputs": outputs, "stored": outputs, "covers": tuple(outputs),
        "__module__": __name__, "__doc__": TextureSizes.__doc__})


class MediaTimeline(AudioNodeTimeline):
    """Start, stop, pause, resume and elapsed time of a looping movie and sound clip."""

    node = "MovieTexture"
    root = "Group"
    further = True
    media = True
    parts = {"Film": "MovieTexture", "Clip": "AudioClip"}
    outputs = {f"{sub}.{name}": ftype for sub in parts for name, ftype in REPORTS.items()}
    stored = {f"{sub}.{name}": "SFTime" for sub in parts for name in TIMES} | {
        f"{sub}.{name}": "SFBool" for sub in parts for name in ("isActive", "isPaused")}
    covers = tuple(f"{sub}.{name}" for sub in parts for name in (*TIMES, *REPORTS))

    def configure(self, rng):
        super().configure(rng)
        for times in self.first.values():       # a clip starts once it is loaded
            for field in ("startTime", "stopTime", "pauseTime"):
                times[field] += 3 / self.clock.fps if times[field] else 0.0

    def files(self, name):
        return {f"{name}-film.movie": movie(0.75), f"{name}-clip.wav": pcm_wave(0.5, 1, 1, 8000)}

    def xml(self, name):
        def node(sub, file, more=""):
            times = " ".join(f'{f}="{encode("SFTime", v)}"' for f, v in self.first[sub].items())
            return f"<{self.parts[sub]} DEF='{name}_{sub}' loop='true' url='\"{name}-{file}\"' {times} {more}/>"
        return (f'<Group DEF="{name}"><Shape><Appearance>{node("Film", "film.movie")}</Appearance><Box/></Shape>'
                f"""<Sound>{node("Clip", "clip.wav", "containerField='source'")}</Sound></Group>""")


class MoviePicture(Model):
    """Which picture of the movie shows, and what the movie reports of itself."""

    node = "MovieTexture"
    further = True
    solo = True
    media = True
    ticks = 40
    clocks = [(8, 0.0), (8, 64.0), (16, 1024.0)]
    feed_ticks = tuple(range(40))
    outputs = {"isActive": "SFBool"}
    stored = {"duration_changed": "SFTime", "width": "SFInt32", "height": "SFInt32", "colorDepth": "SFInt32",
              "hasSound": "SFBool", "speed": "SFFloat"}
    covers = ("url", "load", "duration_changed", "isActive", "width", "height", "colorDepth", "hasSound", "speed",
              "loop", "startTime", "stopTime", "enabled")
    rules = {
        "report": Rule("18.4.2", "duration_changed gives the length of the loaded movie; its size, channels and "
                       "sound are reported with it."),
        "unloaded": Rule("18.4.2", "duration_changed is -1 while no movie is loaded."),
        "before": Rule("18.4.2", "Until it starts the movie shows its first picture, or its last with a negative "
                       "speed."),
        "playing": Rule("18.4.2", "While active it shows the picture at speed times the time since startTime, "
                        "backwards from the end when speed is negative."),
        "cycle": Rule("18.4.2", "A movie with loop FALSE ends after duration / |speed| seconds; with loop TRUE it "
                      "starts again."),
        "stopped": Rule("18.4.2", "A stopped movie keeps showing the picture it stopped at.", "reading"),
        "speed-ignored": Rule("18.4.2", "set_speed sent to an active movie is ignored."),
        "still": Rule("18.4.2", "With speed 0 the first picture shows.", "reading"),
        "disabled": Rule("16.3.3", "A movie that is not enabled does not start, and one switched off stops."),
    }

    def configure(self, rng):
        fps = self.clock.fps
        self.length = rng.choice((4, 6, 12, 40))           # of the movie, in ticks
        self.start = rng.choice((3, 5))
        self.stop = rng.choice((None, None, self.start + rng.randrange(2, 20)))
        self.speed = rng.choice((1.0, 1.0, 2.0, 0.5, -1.0, -0.5, 0.0))
        self.loop = rng.random() < 0.5
        self.loaded = rng.random() < 0.85
        self.enabled = rng.random() < 0.9
        self.off = rng.randrange(self.start + 1, 38) if self.enabled and rng.random() < 0.25 else None
        self.info = rng.choice((1, 8)), rng.choice((2, 4)), rng.randrange(1, 5), rng.random() < 0.5
        self.seconds = self.length / fps
        self.sends.append(Send(self.start + 1, "speed", "SFFloat", 4.0))
        if self.off:
            self.sends.append(Send(self.off, "enabled", "SFBool", False))

    def files(self, name):
        return {f"{name}-a.movie": movie(self.seconds, *self.info)}

    def xml(self, name):
        stop = self.clock.time(self.stop) if self.stop else 0.0
        return (f"<Shape><Appearance><MovieTexture DEF='{name}' url='\"{name}-a.movie\"' speed='{self.speed}' "
                f"startTime='{self.clock.time(self.start)!r}' stopTime='{stop!r}' loop='{str(self.loop).lower()}' "
                f"load='{str(self.loaded).lower()}' enabled='{str(self.enabled).lower()}'/></Appearance><Box/></Shape>")

    def predict(self, sends):
        p = Prediction()
        cycle = self.length / abs(self.speed) if self.speed else None
        ends = [(self.stop, "stopped"), (self.off if any(s.field == "enabled" for s in sends) else None, "disabled")]
        if not self.loop and cycle and self.loaded:
            ends.append((self.start + cycle, "cycle"))
        end, why = min(((at, rule) for at, rule in ends if at is not None), default=(None, None))
        for tick in range(self.clock.ticks):
            if tick > 1:
                p.store(tick, "duration_changed", exact(self.seconds if self.loaded else -1.0),
                        "report" if self.loaded else "unloaded")
                if self.loaded:
                    for field, value in zip(("width", "height", "colorDepth", "hasSound"), self.info):
                        p.store(tick, field, exact(value), "report")
            if not self.enabled:
                p.emit(tick, "isActive", ANY, "disabled", NEVER)
            if not self.loaded:
                if self.enabled:        # when a movie runs that has not come is not said
                    p.emit(tick, "isActive", ANY, "unloaded", OPEN)
                continue
            running = self.enabled and tick >= self.start and (end is None or tick < end)
            if self.enabled and tick == self.start:
                p.emit(tick, "isActive", exact(True), "playing")
            elif self.enabled and end is not None and tick - 1 < end <= tick:
                p.emit(tick, "isActive", exact(False), why)
            if running and tick > self.start:
                p.store(tick, "speed", exact(self.speed), "speed-ignored")
            if tick < 2:
                continue
            if not self.enabled or tick < self.start:
                played, rule = 0.0, "before" if self.enabled else "disabled"
            elif running:
                played, rule = tick - self.start, "playing"
            else:
                played, rule = end - self.start, why
            places = [played * abs(self.speed)]
            if not running and rule != "before" and self.enabled:     # or the last picture drawn before the end
                places.append((min(tick, -(-end // 1)) - 1 - self.start) * abs(self.speed))
            if self.speed == 0:
                rule = "still"
            if not self.enabled and tick > self.start and sends:
                continue        # its speed has changed
            p.frames[tick] = [FrameCheck("", rule, f"the picture at one of {places} ticks",
                                         self.shows([self.at(x) for x in places]), "movies")]
        return p

    def at(self, place):
        """Seconds into the movie; at the seam of a loop both ends will do."""
        wraps = {place % self.length, self.length if place and place % self.length == 0 else place % self.length} \
            if self.loop else {min(place, self.length)}
        return {(self.length - x if self.speed < 0 else x) / self.clock.fps for x in wraps}

    @staticmethod
    def shows(places):
        times = set().union(*places)
        return lambda item: item.get("time") is not None and any(abs(item["time"] - t) < 1e-5 for t in times)


MODELS = [*(refresh(node) for node in FETCHERS), sizes("ImageTexture"), sizes("ImageTexture3D", "depth"),
          MediaTimeline, MoviePicture]
globals().update({model.__name__: model for model in MODELS})      # so that a worker process finds them
