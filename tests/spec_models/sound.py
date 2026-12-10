"""Audio clips and graph activation from clauses 8 and 16.

The clip's input is an uncompressed PCM wave with a known sample count,
duration, and pitch. The graph uses a time-dependent source routed to a
terminal destination. Both models predict field events and stored state
without taking a dependency on audio hardware.
"""

from __future__ import annotations

import io
import random
import struct
import wave

from .framework import Model, Prediction, Rule, Send, exact


def pcm_wave(duration: float, width: int, channels: int, rate: int) -> bytes:
    """Uncompressed PCM with an exact dyadic duration."""
    samples = (64, 128, 192, 128) if width == 1 else (-16384, 0, 16384, 0)
    fmt = "B" if width == 1 else "h"
    frames = b"".join(struct.pack("<" + fmt, sample) * channels for sample in samples)
    stream = io.BytesIO()
    with wave.open(stream, "wb") as audio:
        audio.setparams((channels, width, rate, 0, "NONE", "not compressed"))
        audio.writeframes(frames * (int(duration * rate) // len(samples)))
    return stream.getvalue()


def ellipsoid_radius(front: float, back: float, alignment: float) -> float:
    """Intersection with the ray from an ellipsoid focus, by its polar form."""
    sum_axes = front + back
    return 2 * front * back / (sum_axes - (front - back) * alignment)


def sound_attenuation(distance: float, alignment: float, inner, outer) -> float:
    """Linear amplitude of Sound's 0 dB to -20 dB distance ramp (§16.4.17)."""
    near = ellipsoid_radius(*inner, alignment)
    far = ellipsoid_radius(*outer, alignment)
    if distance <= near:
        return 1.0
    if distance > far:
        return 0.0
    return 10 ** (-(distance - near) / (far - near))


def spatial_attenuation(model: str, distance: float, reference: float,
                        maximum: float, rolloff: float) -> float:
    """SpatialSound's distance equation within its reference and maximum bounds."""
    distance = min(max(distance, reference), maximum)
    if model == "LINEAR":
        return 1 - rolloff * (distance - reference) / (maximum - reference)
    if model == "INVERSE":
        return reference / (reference + rolloff * (distance - reference))
    return (distance / reference) ** -rolloff


class AudioClipTimeline(Model):
    """A single decoded PCM source, with finite playback or an explicit stop."""

    node = "AudioClip"
    root = "Sound"
    parts = {"Clip": "AudioClip"}
    clocks = [(8, 0.0), (8, 8.0)]
    ticks = 36
    audio = True
    outputs = {"Clip.duration_changed": "SFTime", "Clip.isActive": "SFBool",
               "Clip.pitch": "SFFloat", "Clip.isPaused": "SFBool"}
    stored = {"Clip.isActive": "SFBool", "Clip.pitch": "SFFloat", "Clip.isPaused": "SFBool"}
    covers = ("Clip.duration_changed", "Clip.isActive", "Clip.pitch", "Clip.startTime",
              "Clip.stopTime", "Clip.loop", "Clip.pauseTime", "Clip.resumeTime", "Clip.isPaused")
    rules = {
        "pcm-wave": Rule("16.2.6", "An uncompressed PCM WAV source can be played."),
        "duration": Rule("16.4.2", "The loaded PCM duration describes the unpitched cycle."),
        "activate": Rule("8.2.4.3", "A loaded clip starts and sends isActive TRUE when startTime is reached."),
        "cycle": Rule("16.4.2", "One cycle lasts the unpitched duration divided by pitch."),
        "stop": Rule("8.2.4.3", "A stopTime later than startTime interrupts a running clip."),
        "loop": Rule("8.2.4.2", "A looping clip stays active past a cycle end."),
        "pitch-idle": Rule("4.4.2.2", "An inactive clip accepts its new pitch and routes the value."),
        "pitch-active": Rule("16.4.2", "An active clip ignores set_pitch and emits no corresponding change."),
        "pause": Rule("8.2.4.4", "An active clip remains active while pauseTime temporarily freezes playback."),
        "resume": Rule("8.2.4.4", "At resumeTime an active paused clip resumes."),
    }

    def configure(self, rng: random.Random) -> None:
        self.start_tick = rng.choice((4, 5, 6))
        self.duration = rng.choice((0.5, 1.0, 2.0, 30.0))
        rate = 8000 if self.duration == 30.0 else rng.choice((8000, 16000, 48000))
        self.pcm = rng.choice((1, 2)), rng.choice((1, 2)), rate
        self.initial_pitch = rng.choice((0.5, 1.0, 2.0))
        self.kind = rng.choice(("finite", "finite", "loop", "stop", "pause"))
        self.stop_tick = self.start_tick + rng.choice((4, 6, 10)) if self.kind == "stop" else None
        self.pause_tick = self.start_tick + 2 if self.kind == "pause" else None
        if self.kind == "pause":
            self.sends.append(Send(self.start_tick + 4, "Clip.resumeTime", "SFTime",
                                   self.clock.time(self.start_tick + 6)))
        self.sends.append(Send(1, "Clip.pitch", "SFFloat", rng.choice((0.5, 1.0, 2.0))))
        self.sends.append(Send(self.start_tick + 1, "Clip.pitch", "SFFloat", 4.0))

    def files(self, name: str) -> dict[str, bytes]:
        return {f"{name}-source.wav": pcm_wave(self.duration, *self.pcm)}

    def xml(self, name: str) -> str:
        loop = str(self.kind != "finite").lower()
        stop = 0 if self.stop_tick is None else self.clock.time(self.stop_tick)
        pause = 0 if self.pause_tick is None else self.clock.time(self.pause_tick)
        return (f'<Sound DEF="{name}"><AudioClip DEF="{name}_Clip" containerField="source" '
                f'url=\'"{name}-source.wav"\' loop="{loop}" startTime="{self.clock.time(self.start_tick)}" '
                f'stopTime="{stop}" pauseTime="{pause}" pitch="{self.initial_pitch}"/></Sound>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        p.note("pcm-wave")
        p.emit(0, "Clip.duration_changed", exact(self.duration), "duration")
        pitch = self.initial_pitch
        active = paused = False
        end_tick = resume_tick = None
        by_tick = {s.tick: s for s in sends}
        for k in range(self.clock.ticks):
            now = self.clock.time(k)
            rule = "activate"
            if k == self.start_tick:
                active = True
                end_tick = (k + round(self.duration * self.clock.fps / pitch)
                            if self.kind == "finite" else self.stop_tick)
                p.emit(k, "Clip.isActive", exact(True), rule)
            if k == end_tick:
                active = False
                rule = "cycle" if self.kind == "finite" else "stop"
                p.emit(k, "Clip.isActive", exact(False), rule)
            if k == self.pause_tick:
                paused = True
                p.emit(k, "Clip.isPaused", exact(True), "pause")
            if k == resume_tick:
                paused = False
                p.emit(k, "Clip.isPaused", exact(False), "resume")

            event = by_tick.get(k)
            pitch_rule = "pitch-idle"
            if event is not None and event.field == "Clip.pitch":
                if active:
                    pitch_rule = "pitch-active"
                else:
                    pitch = event.value
                    p.emit(k, "Clip.pitch", exact(pitch), pitch_rule)
            if event is not None and event.field == "Clip.resumeTime":
                resume_tick = k + round((event.value - now) * self.clock.fps)

            if paused:
                rule = "pause"
            elif active and self.kind != "finite" and k >= self.start_tick + self.duration * self.clock.fps / pitch:
                rule = "loop"
            p.store(k, "Clip.isActive", exact(active), rule)
            p.store(k, "Clip.isPaused", exact(paused), "pause" if k != resume_tick else "resume")
            p.store(k, "Clip.pitch", exact(pitch), pitch_rule)
        return p


class AudioGraphActivation(Model):
    """Time-dependent oscillator and processor routed to the audio destination."""

    node = "AudioDestination"
    parts = {"Tone": "OscillatorSource", "Processor": "Gain"}
    clocks = [(8, 0.0), (16, 8.0)]
    ticks = 24
    audio = True
    outputs = {"Tone.isActive": "SFBool", "Processor.enabled": "SFBool",
               "enabled": "SFBool"}
    stored = outputs
    covers = ("Tone.isActive", "Tone.startTime", "Tone.stopTime", "Processor.enabled", "enabled")
    rules = {
        "source-clock": Rule("16.3.5", "The audio source uses the time-dependent activation and stop rules."),
        "processor-route": Rule("16.3.5", "The oscillator's activation output can drive a processing node."),
        "destination-route": Rule("4.4.2.2", "The audio destination accepts timestamped changes to enabled."),
    }

    def configure(self, rng: random.Random) -> None:
        self.start = rng.randrange(2, 9)
        self.stop = rng.randrange(12, 21)
        self.frequency = rng.randrange(1, 8) * 110

    def xml(self, name: str) -> str:
        return f"""<AudioDestination DEF="{name}" enabled="false">
          <Gain DEF="{name}_Processor" startTime="{self.clock.time(2 * self.clock.ticks)}" enabled="false">
            <OscillatorSource DEF="{name}_Tone" frequency="{self.frequency}"
              startTime="{self.clock.time(self.start)}" stopTime="{self.clock.time(self.stop)}"/>
          </Gain>
        </AudioDestination>
        <ROUTE fromNode="{name}_Tone" fromField="isActive" toNode="{name}_Processor" toField="set_enabled"/>
        <ROUTE fromNode="{name}_Tone" fromField="isActive" toNode="{name}" toField="set_enabled"/>"""

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        for tick in range(self.clock.ticks):
            active = self.start <= tick < self.stop
            active_fields = (("Tone.isActive", "source-clock"),
                             ("Processor.enabled", "processor-route"),
                             ("enabled", "destination-route"))
            for field, rule in active_fields:
                if tick in (self.start, self.stop):
                    p.emit(tick, field, exact(active), rule)
                p.store(tick, field, exact(active), rule)
        return p


MODELS = [AudioClipTimeline, AudioGraphActivation]
