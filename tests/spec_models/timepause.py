"""TimeSensor pausing and resuming (ISO/IEC 19775-1 8.2.4.4), read from the clause.

A running TimeSensor pauses when now >= pauseTime > resumeTime and resumes at
the first tick when now >= resumeTime > pauseTime. While paused it sends only
isPaused (the framework checks that no other event comes), and its clock is
frozen: on resume fraction_changed continues from
its paused value and elapsedTime does not count the paused span. Every time
lies on the tick grid, so a pause or resume time is reached exactly at a tick.

Not modelled: a sensor that activates while the pause condition holds, a pause
and a resume in one tick, the pauseTime_changed and resumeTime_changed reports,
cycleTime after a pause, an end of cycle in the tick that pauses, an input in a tick that pauses or resumes by time, stopTime, enabled and cycleInterval inputs (the
TimeSensor model covers those without pausing).
"""

from __future__ import annotations

import math
import random
from dataclasses import replace

from .framework import ANY, MAY, OPEN, Model, Prediction, Rule, Send, encode, exact, one_of
from .time import fraction_at


class TimeSensorPause(Model):
    node = "TimeSensor"
    # A second model of TimeSensor, so each case runs in a scene of its own.
    solo = True
    outputs = {"isActive": "SFBool", "isPaused": "SFBool", "cycleTime": "SFTime",
               "time": "SFTime", "fraction_changed": "SFFloat", "elapsedTime": "SFTime"}
    stored = {"pauseTime": "SFTime", "resumeTime": "SFTime"}
    covers = ("pauseTime", "resumeTime", "isPaused", "fraction_changed", "elapsedTime", "time")
    rules = {
        "activate": Rule(
            "8.2.4.3", "An enabled sensor becomes active at the first tick at or after startTime "
            "and sends isActive TRUE with its first outputs."),
        "run": Rule(
            "8.4.1", "While running, each tick sends time = now and the fraction and elapsed "
            "time of the sensor's clock, which stands still while paused."),
        "cycle-time": Rule(
            "8.4.1", "Before any pause, cycleTime is sent when a new cycle begins."),
        "pause": Rule(
            "8.2.4.4", "A running sensor pauses at the first tick when now >= pauseTime > "
            "resumeTime, an input in that tick included, and sends isPaused TRUE."),
        "pause-tick": Rule(
            "8.2.4.4", "The tick that pauses may send the outputs for its own time, which are the "
            "values the clock freezes at.", "reading"),
        "resume": Rule(
            "8.2.4.4", "A paused sensor resumes at the first tick when now >= resumeTime > "
            "pauseTime, an input in that tick included, and stays paused until then even when "
            "the pause condition no longer holds; resuming sends isPaused FALSE.", "reading"),
        "resume-continue": Rule(
            "8.2.4.4", "At the resume tick fraction_changed continues from its paused value and "
            "elapsedTime leaves out the paused span; time is now."),
        "report": Rule(
            "8.2.4.4", "Pausing sends pauseTime_changed with the simulation time of the pause, "
            "and resuming resumeTime_changed with that of the resume, so the fields hold those "
            "times; an input to either field is stored."),
        "end": Rule(
            "8.2.4.3", "With loop FALSE the sensor becomes inactive when its clock reaches the "
            "end of the cycle: final time (the wall time of that moment), fraction 1, then "
            "isActive FALSE.", "reading"),
        "elapsed": Rule(
            "8.2.4.2", "elapsedTime counts from startTime or from the tick that activated the "
            "sensor, less the time spent paused.", "reading"),
        "cycle-open": Rule(
            "8.4.1", "cycleTime on a tick exactly at a cycle boundary, or after a pause (its value "
            "in wall time is not stated), is not compared.", "open"),
        "undetermined": Rule(
            "8.2.4.4", "Activation while the pause condition holds, and a pause and resume in one "
            "tick, are not modelled.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        clock = self.clock
        dt = 1.0 / clock.fps
        self.interval = rng.choice([0.5, 1.0, 1.5, 2.0])
        self.loop = rng.random() < 0.7
        self.start = clock.t0 if rng.random() < 0.6 else clock.time(rng.randrange(1, 12))
        for k in range(1, clock.ticks):
            if rng.random() > 0.12:
                continue
            now = clock.time(k)
            j = rng.randrange(1, 20)
            value = rng.choice([now, now + j * dt, now + j * dt, now - j * dt])
            field = rng.choice(["set_pauseTime", "set_resumeTime"])
            self.sends.append(Send(k, field, "SFTime", value))

    def xml(self, name: str) -> str:
        return (f'<TimeSensor DEF="{name}" startTime="{encode("SFTime", self.start)}" '
                f'loop="{encode("SFBool", self.loop)}" '
                f'cycleInterval="{encode("SFTime", self.interval)}"/>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        start, interval, loop = self.start, self.interval, self.loop
        by_tick = {s.tick: s for s in sends}
        pause_t = resume_t = 0.0
        active = paused = ended = lost = False
        ever_paused = False
        shift = 0.0              # wall time spent paused
        frozen = 0.0             # the clock's time while paused
        activated_at = 0.0
        cycle = 0
        p.initial["isActive"] = (exact(False), "activate")
        p.initial["isPaused"] = (exact(False), "pause")

        def pausing(now):
            return now >= pause_t > resume_t

        def resuming(now):
            return now >= resume_t > pause_t

        def elapsed(clock_t):
            return one_of(clock_t - start, clock_t - activated_at)

        def outputs(k, now, clock_t, rule, presence="must"):
            p.emit(k, "time", exact(now), rule, presence)
            p.emit(k, "fraction_changed", exact(fraction_at(clock_t, start, interval)), rule,
                   presence)
            p.emit(k, "elapsedTime", elapsed(clock_t), "elapsed", presence)

        def lose(k):
            nonlocal lost
            lost = True
            p.events.pop(k, None)
            # A transition report and an input can write the same field in
            # this timestamp. This model leaves their order and final storage open.
            p.stored.pop(k, None)
            for name in self.outputs:
                p.emit(k, name, ANY, "undetermined", OPEN)

        for k in range(clock.ticks):
            now = clock.time(k)
            s = by_tick.get(k)
            if lost:
                for name in self.outputs:
                    p.emit(k, name, ANY, "undetermined", OPEN)
                continue
            stepped = False     # outputs for now were predicted before the input
            changed = False     # isPaused changed by time this tick
            # What time alone causes comes before the tick's input.
            if not active and not ended and now >= start:
                if pausing(now):
                    lose(k)
                    continue
                active, activated_at = True, now
                cycle = math.floor((now - start) / interval)
                began = start + cycle * interval
                p.emit(k, "isActive", exact(True), "activate")
                if began == now and cycle >= 1:
                    p.emit(k, "cycleTime", ANY, "cycle-open", MAY)
                else:
                    p.emit(k, "cycleTime", exact(began), "cycle-time")
                outputs(k, now, now, "activate")
                stepped = True
            elif active and not paused:
                clock_t = now - shift
                end_at = start + interval
                if not loop and clock_t >= end_at and pausing(now):
                    lose(k)
                    continue
                if not loop and clock_t >= end_at:
                    p.emit(k, "time", exact(end_at + shift), "end")
                    p.emit(k, "fraction_changed", exact(1.0), "end")
                    p.emit(k, "elapsedTime", ANY, "elapsed", MAY)
                    p.emit(k, "isActive", exact(False), "end")
                    if math.floor((clock_t - start) / interval) > cycle and end_at != clock_t:
                        p.emit(k, "cycleTime", ANY, "cycle-open", MAY)
                    active, ended = False, True
                elif pausing(now) and (loop or clock_t < end_at):
                    pause_t = now
                    p.store(k, "pauseTime", exact(now), "report")
                    p.emit(k, "isPaused", exact(True), "pause")
                    outputs(k, now, clock_t, "pause-tick", MAY)
                    paused, frozen, ever_paused, changed = True, clock_t, True, True
                else:
                    index = math.floor((clock_t - start) / interval)
                    if index > cycle:
                        if ever_paused or start + index * interval == clock_t:
                            p.emit(k, "cycleTime", ANY, "cycle-open", MAY)
                        else:
                            p.emit(k, "cycleTime", exact(start + index * interval), "cycle-time")
                        cycle = index
                    outputs(k, now, clock_t, "run")
                    stepped = True
            elif paused:
                if resuming(now):
                    resume_t = now
                    p.store(k, "resumeTime", exact(now), "report")
                    p.emit(k, "isPaused", exact(False), "resume")
                    shift += now - (frozen + shift)
                    outputs(k, now, frozen, "resume-continue")
                    p.emit(k, "cycleTime", ANY, "cycle-open", MAY)
                    paused, changed = False, True
                    stepped = True
            if s is None:
                continue
            if changed:
                lose(k)          # a report and an input to the field in one timestamp
                continue
            if s.field == "set_pauseTime":
                pause_t = s.value
                p.store(k, "pauseTime", exact(pause_t), "report")
            else:
                resume_t = s.value
                p.store(k, "resumeTime", exact(resume_t), "report")
            if active and not paused and pausing(now):
                if changed:
                    lose(k)
                    continue
                # The outputs for now, if sent before the input, are the frozen ones.
                p.events[k] = [
                    replace(out, presence=MAY,
                            rule="pause-tick" if out.rule in ("run", "activate") else out.rule)
                    if out.field in ("time", "fraction_changed", "elapsedTime") else out
                    for out in p.events.get(k, [])]
                if not stepped:
                    outputs(k, now, now - shift, "pause-tick", MAY)
                p.emit(k, "isPaused", exact(True), "pause")
                pause_t = now
                p.store(k, "pauseTime", exact(now), "report")
                paused, frozen, ever_paused = True, now - shift, True
            elif paused and resuming(now):
                if changed:
                    lose(k)
                    continue
                p.emit(k, "isPaused", exact(False), "resume")
                resume_t = now
                p.store(k, "resumeTime", exact(now), "report")
                shift += now - (frozen + shift)
                outputs(k, now, frozen, "resume-continue")
                p.emit(k, "cycleTime", ANY, "cycle-open", MAY)
                paused = False
            elif not active and not ended and pausing(now) and now >= start:
                lose(k)
        return p


MODELS = [TimeSensorPause]
